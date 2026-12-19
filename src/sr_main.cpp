#include "sr_main.h"
#include "other_image.h"

//#endif // _WIN32

#include <cmath>
#include <cctype>
#include <atomic>
#include <csignal>
#include <thread>

static TaskQueue Todecode;
static TaskQueue Toproc;
static TaskQueue Toencode;
static TaskQueue Tosave;

static const size_t MAX_SHARED_MODELS = 5;
struct SharedModelEntry
{
    std::shared_ptr<const SuperResolution> model;
    std::list<int>::iterator lruIt;
};
static std::map<int, SharedModelEntry> SharedModels;
static std::list<int> SharedModelsLru;

static std::vector<SrModelInfo> RegisteredModels;
static bool BuiltinModelsInitialized = false;

static inline int sr_model_key_to_index(int modelKey)
{
    return modelKey * 2 + 1;
}

static inline int sr_model_index_to_key(int modelIndex)
{
    if (modelIndex < 1)
        return -1;
    return (modelIndex - 1) / 2;
}

static inline bool sr_is_tta_model_index(int modelIndex)
{
    return modelIndex >= 1 && ((modelIndex - 1) % 2 == 1);
}

static void ensure_builtin_models_registered_locked();
static bool sr_model_needs_color_detect(int initModel);
static bool sr_is_grayscale_image(const Task& v);

#if _WIN32
static std::wstring utf8_to_wstring(const std::string& str)
{
    if (str.empty())
        return std::wstring();
    int len = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), (int)str.size(), NULL, 0);
    if (len <= 0)
        return std::wstring(str.begin(), str.end());
    std::wstring wstr(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.c_str(), (int)str.size(), &wstr[0], len);
    return wstr;
}
#endif

static void evict_shared_models_for_insert()
{
    while (SharedModels.size() >= MAX_SHARED_MODELS && !SharedModelsLru.empty())
    {
        int oldestKey = SharedModelsLru.back();
        SharedModelsLru.pop_back();
        auto it = SharedModels.find(oldestKey);
        if (it != SharedModels.end())
        {
            sr_printf(stdout, "[SR_VULKAN] evict model %s, index:%d\n", it->second.model->mode_name.c_str(), oldestKey);
            SharedModels.erase(it);
        }
    }
}

static void insert_shared_model(int modelKey, const std::shared_ptr<const SuperResolution>& model)
{
    auto existing = SharedModels.find(modelKey);
    if (existing != SharedModels.end())
    {
        SharedModelsLru.erase(existing->second.lruIt);
        SharedModels.erase(existing);
    }
    evict_shared_models_for_insert();
    SharedModelsLru.push_front(modelKey);
    SharedModelEntry entry;
    entry.model = model;
    entry.lruIt = SharedModelsLru.begin();
    SharedModels[modelKey] = entry;
}

static void clear_shared_models()
{
    std::lock_guard<std::mutex> lock(g_load_model);
    SharedModels.clear();
    SharedModelsLru.clear();
}


static int GpuId;
static int TotalJobsProc = 0;
static int TotalJobsDecode = 0;
static int TotalJobsEncode = 0;
static int NumThreads = 1;          // cpu threads
static std::atomic<int> AutoTaskId(1);

static int GlobalWebpQuality = 100;
static int RealcuganSyncgap = 1;
static bool GlobalAutoTransform = true;

static bool IsDebug = false;

SrChar GlobalModelPath[1024] = {0};
SrChar DefaultModelPath[1024] = {0};



int sr_getData2(SrTaskResult& result, unsigned int timeout)
{
    Task v;

    Tosave.get(v, timeout);
    if (v.id == 0)
    {
        sr_set_error("sr_vulkan already stop");
        return -1;
    }

    if (v.id == -233)
    {
        sr_set_error("sr_vulkan already stop");
        return -1;
    }
    result.callBack = v.callBack;
    result.inFormat = v.load_format;
    result.inWidth = v.inWidth;
    result.inHeight = v.inHeight;
    result.outWidth = v.outWidth;
    result.outHeight = v.outHeight;
    result.modelIndex = v.modelIndex;
    result.isAnimated = v.isAnimated;
    if (v.fileDate) {
        free(v.fileDate);
        v.fileDate = NULL;
    }
    v.clear_in_image();
    v.clear_out_image();

    result.decodeTick = v.decode_tick;
    result.procTick = v.proc_tick;
    result.encodeTick = v.encode_tick;
    result.isSuc = v.isSuc;

    if (!v.isSuc) {
        if (v.out) {
            free(v.out);
            v.out = NULL;
        }
        result.out = NULL;
        result.outSize = 0;
        result.format.clear();
        result.outWidth = 0;
        result.outHeight = 0;
        result.tick = 0;
        result.err = v.err;
        sr_set_error(v.err.c_str());
        return v.id;
    }
    result.out = v.out;
    result.outSize = v.outSize;

    v.out = NULL;
    result.format = v.save_format;
    result.tick = v.all_tick;
    result.err.clear();
    return v.id;
}

int sr_getData(void*& out, unsigned long& outSize, double& tick, int& callBack, char * format, unsigned int timeout = 10)
{
    SrTaskResult result;
    int sts = sr_getData2(result, timeout);
    if (sts <= 0)
    {
        return sts;
    }
    callBack = result.callBack;
    if (!result.isSuc)
    {
        return sts;
    }
    out = result.out;
    outSize = result.outSize;
    snprintf(format, 16, "%s", result.format.c_str());
    tick = result.tick;
    return sts;
}

static bool is_valid_model_index(int modelIndex)
{
    if (modelIndex < 0)
        return true;
    int modelKey = sr_model_index_to_key(modelIndex);
    if (modelKey < 0)
        return false;
    std::lock_guard<std::mutex> lock(g_load_model);
    ensure_builtin_models_registered_locked();
    return modelKey < static_cast<int>(RegisteredModels.size());
}

void* sr_decode(void* args)
{
    for (;;)
    {
        Task v;
        Todecode.get(v);
        if (v.id == -233 || IsExitFlag)
        {
            v.clear_all();
            break;
        }
        if (!is_valid_model_index(v.modelIndex))
        {
            if (v.fileDate) {
                free(v.fileDate);
                v.fileDate = NULL;
            }
            v.err = "invalid model index";
            v.isSuc = false;
            Tosave.put(v);
            continue;
        }
        struct timespec start;
        timespec_get(&start, TIME_UTC);
        bool isSuc = to_load(v);
        v.update_decode_ms(start);
        if (v.fileDate) {
            free(v.fileDate);
            v.fileDate = NULL;
        }
        if (isSuc)
        {
            if (!v.inImage.empty() && v.inImage.front())
            {
                v.inWidth = v.inImage.front()->w;
                v.inHeight = v.inImage.front()->h;
                v.isAnimated = (v.inImage.size() > 1);
            }
            if (v.modelIndex < 0 && !v.inImage.empty()) {
                if (v.toH <= 0 || v.toW <= 0)
                {
                    v.toW = ceil(v.scale * v.inImage.front()->w);
                    v.toH = ceil(v.scale * v.inImage.front()->h);
                }
                v.outImage = v.inImage;
                v.inImage.clear();
                Toencode.put(v);
            }
            else {
                Toproc.put(v);
            }
        }
        else
        {
            v.isSuc = false;
            Tosave.put(v);
        }
    }
    return NULL;
}
void* sr_encode(void* args)
{
    for (;;)
    {
        Task v;
        Toencode.get(v);
        if (v.id == -233 || IsExitFlag)
        {
            v.clear_all();
            break;
        }

        struct timespec start;
        timespec_get(&start, TIME_UTC);
        bool isSuc = to_save(v);
        if (isSuc && !v.outImage.empty() && v.outImage.front())
        {
            v.outWidth = v.outImage.front()->w;
            v.outHeight = v.outImage.front()->h;
        }
        v.clear_out_image();
        v.update_encode_ms(start);
        v.update_all_ms();
        sr_printf(stdout, "[SR_VULKAN] end encode imageId :%d, decode:%.2fs, proc:%.2fs, encode:%.2fs, \n",
            v.callBack, v.decode_tick, v.proc_tick, v.encode_tick);

        if (isSuc)
        {
            Tosave.put(v);
        }
        else
        {
            const char* err = stbi_failure_reason();
            if (err && v.err.empty())
            {
                v.err = err;
            }
            v.isSuc = false; 
            Tosave.put(v);
        }

    }
    return NULL;
}
void* sr_process_data(Task &v, const SuperResolution* waifu2x, bool tta_mode, LoadThreadParams* ltp)
{
    struct timespec start;
    timespec_get(&start, TIME_UTC);

    const char* name;
    if (GpuId >= 0)
        name = ncnn::get_gpu_info(GpuId).device_name();
    else
        name = "cpu";

    if (v.toH <= 0 || v.toW <= 0)
    {
        sr_printf(stdout, "[SR_VULKAN] start encode thread: %d, imageId :%d, gpu:%s, format:%s, model:%s, noise:%d, scale:%d, to_scale:%.2f, tta:%d, tileSize:%d, to_tile:%d\n",
            ltp->thread_id, v.callBack, name, v.save_format.c_str(), waifu2x->mode_name.c_str(), waifu2x->noise, waifu2x->scale, v.scale, tta_mode, waifu2x->tilesize, v.tileSize);
    }
    else {
        sr_printf(stdout, "[SR_VULKAN] start encode thread: %d, imageId :%d, gpu:%s, format:%s, model:%s, noise:%d, scale:%d, to_size:%d_%d, tta:%d, tileSize:%d, to_tile:%d\n",
            ltp->thread_id, v.callBack, name, v.save_format.c_str(), waifu2x->mode_name.c_str(), waifu2x->noise, waifu2x->scale, v.toW, v.toH, tta_mode, waifu2x->tilesize, v.tileSize);
    }
    int scale_run_count = 1;
    int frame = 0;
    for (std::list<ncnn::Mat*>::iterator in = v.inImage.begin(); in != v.inImage.end(); in++)
    {
        frame++;
        ncnn::Mat& inimage = **in;
        if (in == v.inImage.begin())
        {
            if (v.toH <= 0 || v.toW <= 0)
            {
                v.toH = ceil(v.scale * inimage.h);
                v.toW = ceil(v.scale * inimage.w);
            }

            //if (c == 4)
            //{
            //    v.file = "png";
            //}
            //waifu2x->process(v.inimage, v.outimage);
            scale_run_count = 1;

            if (waifu2x->scale <= 1)
            {
                scale_run_count = 1;
            }
            else if (v.toH > 0 && v.toW > 0 && inimage.h > 0 && inimage.w > 0)
            {
                scale_run_count = std::max(int(ceil(v.toW * 1.0 / inimage.w)), scale_run_count);
                scale_run_count = std::max(int(ceil(v.toH * 1.0 / inimage.h)), scale_run_count);
                scale_run_count = ceil(log(scale_run_count) / log(waifu2x->scale));
                scale_run_count = std::max(scale_run_count, 1);
            }
        }
        int toW = inimage.w * pow(waifu2x->scale, scale_run_count);
        int toH = inimage.h * pow(waifu2x->scale, scale_run_count);
        ncnn::Mat* outimage = new ncnn::Mat(toW, toH, (size_t)inimage.elemsize, (int)inimage.elemsize);

        for (int i = 0; i < scale_run_count; i++)
        {
            if (i == scale_run_count - 1)
            {
                sr_printf(stdout, "[SR_VULKAN] start encode thread:%d, imageId :%d, count:%d, frame:%d, h:%d->%d, w:%d->%d \n",
                    ltp->thread_id, v.callBack, i + 1, frame, inimage.h, outimage->h, inimage.w, outimage->w);
                waifu2x->process(inimage, *outimage, v.tileSize, tta_mode);
                inimage.release();
            }
            else
            {
                ncnn::Mat tmpimage(inimage.w * waifu2x->scale, inimage.h * waifu2x->scale, (size_t)inimage.elemsize, (int)inimage.elemsize);
                sr_printf(stdout, "[SR_VULKAN] start encode thread:%d, imageId :%d, count:%d, frame:%d, h:%d->%d, w:%d->%d \n",
                    ltp->thread_id, v.callBack, i + 1, frame, inimage.h, tmpimage.h, inimage.w, tmpimage.w);
                waifu2x->process(inimage, tmpimage, v.tileSize, tta_mode);
                inimage.release();
                inimage = tmpimage;
            }
        }
        v.outImage.push_back(outimage);

    }
    v.update_proc_ms(start);
    v.clear_in_image();
    Toencode.put(v);
    return NULL;
}

void* sr_proc(void* args)
{
    LoadThreadParams* ltp = (LoadThreadParams*)args;
    for (;;)
    {
        Task v;
        Toproc.get(v);
        if (v.id == -233 || IsExitFlag)
        {
            v.clear_all();
            break;
        }
        bool isGrayscale = false;
        if (sr_model_needs_color_detect(v.modelIndex))
        {
            isGrayscale = sr_is_grayscale_image(v);
        }
        int resolvedModelIndex = sr_resolve_model_index(v.modelIndex, v.inHeight, isGrayscale);
        if (resolvedModelIndex != v.modelIndex)
        {
            sr_printf(stdout, "[SR_VULKAN] thread:%d, auto model %s (h:%d, gray:%d) -> %s (index:%d)\n",
                ltp->thread_id, sr_get_model_name(v.modelIndex).c_str(), v.inHeight, isGrayscale ? 1 : 0,
                sr_get_model_name(resolvedModelIndex).c_str(), resolvedModelIndex);
            v.modelIndex = resolvedModelIndex;
        }
        std::shared_ptr<const SuperResolution> waifu2x;
        int sts = sr_check_init_model(v.modelIndex, ltp, waifu2x);
        if (sts < 0 || !waifu2x)
        {
            v.err = sr_get_error();
            v.isSuc = false;
            Tosave.put(v);
            continue;
        }

        bool tta = sr_is_tta_model_index(v.modelIndex);
        sr_process_data(v, waifu2x.get(), tta, ltp);
    }
    delete ltp;
    return NULL;
}

void* sr_to_stop(void* args)
{
    for (size_t i = 0; i < OtherThreads.size(); i++)
    {
        if (OtherThreads[i])
        {
            OtherThreads[i]->join();
            delete OtherThreads[i];
        }
    }
    OtherThreads.clear();

    for (size_t i = 0; i < ProcThreads.size(); i++)
    {
        if (ProcThreads[i])
        {
            ProcThreads[i]->join();
            delete ProcThreads[i];
        }
    }
    ProcThreads.clear();

    clear_shared_models();

    sr_clear();
    ncnn::destroy_gpu_instance();
    return 0;
}

const char* sr_engine_to_string(SrEngine engine)
{
    switch (engine)
    {
    case SrEngine::Waifu2x:
        return "waifu2x";
    case SrEngine::RealCUGAN:
        return "realcugan";
    case SrEngine::RealSR:
        return "realsr";
    case SrEngine::RealESRGAN:
        return "realesrgan";
    }
    return "realesrgan";
}

bool sr_parse_engine(const char* engineStr, SrEngine& outEngine)
{
    if (!engineStr || engineStr[0] == '\0')
    {
        outEngine = SrEngine::RealESRGAN;
        return true;
    }
    std::string lower;
    for (const char* p = engineStr; *p; ++p)
    {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*p))));
    }
    if (lower == "waifu2x")
    {
        outEngine = SrEngine::Waifu2x;
        return true;
    }
    if (lower == "realcugan")
    {
        outEngine = SrEngine::RealCUGAN;
        return true;
    }
    if (lower == "realsr")
    {
        outEngine = SrEngine::RealSR;
        return true;
    }
    if (lower == "realesrgan")
    {
        outEngine = SrEngine::RealESRGAN;
        return true;
    }
    return false;
}

static bool sr_engine_supports_cpu(SrEngine engine)
{
    return engine != SrEngine::RealESRGAN;
}

static std::unique_ptr<SuperResolution> sr_create_engine(
    SrEngine engine, int gpuId, bool tta_mode, int num_threads, const char* name)
{
    switch (engine)
    {
    case SrEngine::Waifu2x:
        return std::unique_ptr<SuperResolution>(new Waifu2x(gpuId, tta_mode, num_threads, name));
    case SrEngine::RealCUGAN:
    {
        RealCUGAN* model = new RealCUGAN(gpuId, tta_mode, num_threads, name);
        model->syncgap = RealcuganSyncgap;
        return std::unique_ptr<SuperResolution>(model);
    }
    case SrEngine::RealSR:
        return std::unique_ptr<SuperResolution>(new RealSR(gpuId, tta_mode, num_threads, name));
    case SrEngine::RealESRGAN:
        return std::unique_ptr<SuperResolution>(new RealESRGAN(gpuId, tta_mode, num_threads, name));
    }
    return nullptr;
}

static void sr_resolve_model_paths(const SrModelInfo& info, SrPath& paramPath, SrPath& binPath)
{
#if _WIN32
    std::wstring wdir = utf8_to_wstring(info.modelDir);
    std::wstring wfile = utf8_to_wstring(info.fileName);
    std::wstring baseDir = (sr_get_path_size() > 0) ? std::wstring(GlobalModelPath) : std::wstring(DefaultModelPath);
    std::wstring fullDir;
    bool isAbs = (!wdir.empty() && ((wdir.size() >= 2 && wdir[1] == L':') || wdir[0] == L'/' || wdir[0] == L'\\'));
    if (wdir.empty())
    {
        fullDir = baseDir;
    }
    else if (isAbs || baseDir.empty())
    {
        fullDir = wdir;
    }
    else
    {
        fullDir = baseDir + L"/" + wdir;
    }
    paramPath = fullDir.empty() ? (wfile + L".param") : (fullDir + L"/" + wfile + L".param");
    binPath = fullDir.empty() ? (wfile + L".bin") : (fullDir + L"/" + wfile + L".bin");
#else
    std::string baseDir = (sr_get_path_size() > 0) ? std::string(GlobalModelPath) : std::string(DefaultModelPath);
    std::string fullDir;
    bool isAbs = (!info.modelDir.empty() && info.modelDir[0] == '/');
    if (info.modelDir.empty())
    {
        fullDir = baseDir;
    }
    else if (isAbs || baseDir.empty())
    {
        fullDir = info.modelDir;
    }
    else
    {
        fullDir = baseDir + "/" + info.modelDir;
    }
    paramPath = fullDir.empty() ? (info.fileName + ".param") : (fullDir + "/" + info.fileName + ".param");
    binPath = fullDir.empty() ? (info.fileName + ".bin") : (fullDir + "/" + info.fileName + ".bin");
#endif
}

static int sr_register_model_locked(
    const char* modelName,
    const char* modelDir,
    int scale,
    int prepadding,
    SrEngine engine,
    int noise,
    const char* fileName,
    bool isBuiltin)
{
    std::string nameStr(modelName);
    std::string dirStr = modelDir ? std::string(modelDir) : std::string();
    std::string fileStr = (fileName && fileName[0] != '\0') ? std::string(fileName) : nameStr;

    for (size_t i = 0; i < RegisteredModels.size(); ++i)
    {
        SrModelInfo& existing = RegisteredModels[i];
        if (existing.name == nameStr && existing.modelDir == dirStr)
        {
            bool changed = (existing.fileName != fileStr
                || existing.engine != engine
                || existing.scale != scale
                || existing.noise != noise
                || existing.prepadding != prepadding);
            if (changed)
            {
                existing.fileName = fileStr;
                existing.engine = engine;
                existing.scale = scale;
                existing.noise = noise;
                existing.prepadding = prepadding;
                auto cached = SharedModels.find(static_cast<int>(i));
                if (cached != SharedModels.end())
                {
                    SharedModelsLru.erase(cached->second.lruIt);
                    SharedModels.erase(cached);
                }
            }
            return existing.index;
        }
    }

    int modelKey = static_cast<int>(RegisteredModels.size());
    SrModelInfo info;
    info.index = sr_model_key_to_index(modelKey);
    info.name = nameStr;
    info.modelDir = dirStr;
    info.fileName = fileStr;
    info.engine = engine;
    info.scale = scale;
    info.noise = noise;
    info.prepadding = prepadding;
    info.isBuiltin = isBuiltin;
    RegisteredModels.push_back(info);
    return info.index;
}

static int sr_find_model_index_by_name_locked(const char* name)
{
    if (!name)
        return -1;
    for (size_t i = 0; i < RegisteredModels.size(); ++i)
    {
        if (RegisteredModels[i].name == name)
            return RegisteredModels[i].index;
    }
    return -1;
}

static int sr_register_auto_model_locked(
    const char* modelName,
    const char* modelDir,
    int scale,
    int prepadding,
    SrEngine engine,
    const std::vector<SrHeightModelRule>& rules,
    bool isBuiltin)
{
    int modelKey = static_cast<int>(RegisteredModels.size());
    SrModelInfo info;
    info.index = sr_model_key_to_index(modelKey);
    info.name = modelName;
    info.modelDir = modelDir ? std::string(modelDir) : std::string();
    info.fileName.clear();
    info.engine = engine;
    info.scale = scale;
    info.noise = -1;
    info.prepadding = prepadding;
    info.isBuiltin = isBuiltin;
    info.heightRules = rules;
    RegisteredModels.push_back(info);
    return info.index;
}

static int sr_register_color_auto_model_locked(
    const char* modelName,
    const char* modelDir,
    int scale,
    int prepadding,
    SrEngine engine,
    int colorTargetModelIndex,
    int grayTargetModelIndex,
    bool isBuiltin)
{
    int modelKey = static_cast<int>(RegisteredModels.size());
    SrModelInfo info;
    info.index = sr_model_key_to_index(modelKey);
    info.name = modelName;
    info.modelDir = modelDir ? std::string(modelDir) : std::string();
    info.fileName.clear();
    info.engine = engine;
    info.scale = scale;
    info.noise = -1;
    info.prepadding = prepadding;
    info.isBuiltin = isBuiltin;
    info.colorTargetModelIndex = colorTargetModelIndex;
    info.grayTargetModelIndex = grayTargetModelIndex;
    RegisteredModels.push_back(info);
    return info.index;
}

static bool sr_model_needs_color_detect(int initModel)
{
    int modelKey = sr_model_index_to_key(initModel);
    if (modelKey < 0)
        return false;
    std::lock_guard<std::mutex> lock(g_load_model);
    ensure_builtin_models_registered_locked();
    if (modelKey >= static_cast<int>(RegisteredModels.size()))
        return false;
    const SrModelInfo& info = RegisteredModels[modelKey];
    return info.colorTargetModelIndex > 0 || info.grayTargetModelIndex > 0;
}

static bool sr_is_grayscale_image(const Task& v)
{
    if (v.inImage.empty() || !v.inImage.front())
        return false;
    const ncnn::Mat& img = *v.inImage.front();
    const int w = img.w;
    const int h = img.h;
    const int c = img.elempack;
    if (w <= 0 || h <= 0 || (c != 3 && c != 4) || !img.data)
        return false;

    const unsigned char* data = static_cast<const unsigned char*>(img.data);
    const size_t totalPixels = static_cast<size_t>(w) * static_cast<size_t>(h);
    const size_t step = (totalPixels > 65536) ? (totalPixels / 65536) : 1;

    size_t validPixels = 0;
    size_t coloredPixels = 0;
    size_t vividPixels = 0;

    for (size_t idx = 0; idx < totalPixels; idx += step)
    {
        const unsigned char* px = data + idx * static_cast<size_t>(c);
        if (c == 4 && px[3] < 16)
            continue;
        ++validPixels;
        int r = px[0];
        int g = px[1];
        int b = px[2];
        int maxv = std::max(r, std::max(g, b));
        int minv = std::min(r, std::min(g, b));
        int diff = maxv - minv;
        if (diff > 24)
        {
            ++coloredPixels;
            if (diff > 48)
                ++vividPixels;
        }
    }

    if (validPixels == 0)
        return true;

    // Color if >= 1.0% visible pixels have chroma diff > 24 or >= 0.2% have chroma diff > 48
    if (coloredPixels * 100 >= validPixels)
        return false;
    if (vividPixels * 500 >= validPixels)
        return false;
    return true;
}

static int sr_resolve_model_index_locked(int initModel, int inHeight, bool isGrayscale)
{
    if (initModel < 1)
        return initModel;

    bool tta = sr_is_tta_model_index(initModel);
    int curIndex = initModel;

    for (int depth = 0; depth < 4; ++depth)
    {
        int modelKey = sr_model_index_to_key(curIndex);
        if (modelKey < 0 || modelKey >= static_cast<int>(RegisteredModels.size()))
            return curIndex;

        const SrModelInfo& info = RegisteredModels[modelKey];
        int nextTarget = -1;

        if (info.colorTargetModelIndex > 0 || info.grayTargetModelIndex > 0)
        {
            nextTarget = isGrayscale ? info.grayTargetModelIndex : info.colorTargetModelIndex;
            if (nextTarget <= 0)
                nextTarget = isGrayscale ? info.colorTargetModelIndex : info.grayTargetModelIndex;
        }
        else if (!info.heightRules.empty())
        {
            for (size_t i = 0; i < info.heightRules.size(); ++i)
            {
                const SrHeightModelRule& rule = info.heightRules[i];
                if (rule.maxHeight <= 0 || inHeight <= rule.maxHeight)
                {
                    nextTarget = rule.targetModelIndex;
                    break;
                }
            }
            if (nextTarget <= 0)
                nextTarget = info.heightRules.back().targetModelIndex;
        }
        else
        {
            return curIndex;
        }

        if (nextTarget <= 0)
            return curIndex;
        curIndex = nextTarget + (tta ? 1 : 0);
    }
    return curIndex;
}

static void ensure_builtin_models_registered_locked()
{
    if (BuiltinModelsInitialized)
        return;
    BuiltinModelsInitialized = true;

    struct BuiltinModelEntry
    {
        const char* name;
        const char* modelDir;
        SrEngine engine;
        int scale;
        int noise;
        int prepadding;
        const char* fileName; // NULL or "" means same as name
    };

    static const BuiltinModelEntry BuiltinModels[] = {
        // Waifu2x CUnet
        {"WAIFU2X_CUNET_UP1X_DENOISE0X", "waifu2x/models-cunet", SrEngine::Waifu2x, 1, 0, 28, "noise0_model"},
        {"WAIFU2X_CUNET_UP1X_DENOISE1X", "waifu2x/models-cunet", SrEngine::Waifu2x, 1, 1, 28, "noise1_model"},
        {"WAIFU2X_CUNET_UP1X_DENOISE2X", "waifu2x/models-cunet", SrEngine::Waifu2x, 1, 2, 28, "noise2_model"},
        {"WAIFU2X_CUNET_UP1X_DENOISE3X", "waifu2x/models-cunet", SrEngine::Waifu2x, 1, 3, 28, "noise3_model"},
        {"WAIFU2X_CUNET_UP2X", "waifu2x/models-cunet", SrEngine::Waifu2x, 2, -1, 18, "scale2.0x_model"},
        {"WAIFU2X_CUNET_UP2X_DENOISE0X", "waifu2x/models-cunet", SrEngine::Waifu2x, 2, 0, 18, "noise0_scale2.0x_model"},
        {"WAIFU2X_CUNET_UP2X_DENOISE1X", "waifu2x/models-cunet", SrEngine::Waifu2x, 2, 1, 18, "noise1_scale2.0x_model"},
        {"WAIFU2X_CUNET_UP2X_DENOISE2X", "waifu2x/models-cunet", SrEngine::Waifu2x, 2, 2, 18, "noise2_scale2.0x_model"},
        {"WAIFU2X_CUNET_UP2X_DENOISE3X", "waifu2x/models-cunet", SrEngine::Waifu2x, 2, 3, 18, "noise3_scale2.0x_model"},

        // Waifu2x UpConv-7 Anime
        {"WAIFU2X_ANIME_UP2X", "waifu2x/models-upconv_7_anime_style_art_rgb", SrEngine::Waifu2x, 2, -1, 7, "scale2.0x_model"},
        {"WAIFU2X_ANIME_UP2X_DENOISE0X", "waifu2x/models-upconv_7_anime_style_art_rgb", SrEngine::Waifu2x, 2, 0, 7, "noise0_scale2.0x_model"},
        {"WAIFU2X_ANIME_UP2X_DENOISE1X", "waifu2x/models-upconv_7_anime_style_art_rgb", SrEngine::Waifu2x, 2, 1, 7, "noise1_scale2.0x_model"},
        {"WAIFU2X_ANIME_UP2X_DENOISE2X", "waifu2x/models-upconv_7_anime_style_art_rgb", SrEngine::Waifu2x, 2, 2, 7, "noise2_scale2.0x_model"},
        {"WAIFU2X_ANIME_UP2X_DENOISE3X", "waifu2x/models-upconv_7_anime_style_art_rgb", SrEngine::Waifu2x, 2, 3, 7, "noise3_scale2.0x_model"},

        // Waifu2x UpConv-7 Photo
        {"WAIFU2X_PHOTO_UP2X", "waifu2x/models-upconv_7_photo", SrEngine::Waifu2x, 2, -1, 7, "scale2.0x_model"},
        {"WAIFU2X_PHOTO_UP2X_DENOISE0X", "waifu2x/models-upconv_7_photo", SrEngine::Waifu2x, 2, 0, 7, "noise0_scale2.0x_model"},
        {"WAIFU2X_PHOTO_UP2X_DENOISE1X", "waifu2x/models-upconv_7_photo", SrEngine::Waifu2x, 2, 1, 7, "noise1_scale2.0x_model"},
        {"WAIFU2X_PHOTO_UP2X_DENOISE2X", "waifu2x/models-upconv_7_photo", SrEngine::Waifu2x, 2, 2, 7, "noise2_scale2.0x_model"},
        {"WAIFU2X_PHOTO_UP2X_DENOISE3X", "waifu2x/models-upconv_7_photo", SrEngine::Waifu2x, 2, 3, 7, "noise3_scale2.0x_model"},

        // Real-CUGAN Pro
        {"REALCUGAN_PRO_UP2X", "realcugan/models-pro", SrEngine::RealCUGAN, 2, -1, 18, "up2x-no-denoise"},
        {"REALCUGAN_PRO_UP2X_CONSERVATIVE", "realcugan/models-pro", SrEngine::RealCUGAN, 2, -1, 18, "up2x-conservative"},
        {"REALCUGAN_PRO_UP2X_DENOISE3X", "realcugan/models-pro", SrEngine::RealCUGAN, 2, 3, 18, "up2x-denoise3x"},
        {"REALCUGAN_PRO_UP3X", "realcugan/models-pro", SrEngine::RealCUGAN, 3, -1, 14, "up3x-no-denoise"},
        {"REALCUGAN_PRO_UP3X_CONSERVATIVE", "realcugan/models-pro", SrEngine::RealCUGAN, 3, -1, 14, "up3x-conservative"},
        {"REALCUGAN_PRO_UP3X_DENOISE3X", "realcugan/models-pro", SrEngine::RealCUGAN, 3, 3, 14, "up3x-denoise3x"},

        // Real-CUGAN SE
        {"REALCUGAN_SE_UP2X", "realcugan/models-se", SrEngine::RealCUGAN, 2, -1, 18, "up2x-no-denoise"},
        {"REALCUGAN_SE_UP2X_CONSERVATIVE", "realcugan/models-se", SrEngine::RealCUGAN, 2, -1, 18, "up2x-conservative"},
        {"REALCUGAN_SE_UP2X_DENOISE1X", "realcugan/models-se", SrEngine::RealCUGAN, 2, 1, 18, "up2x-denoise1x"},
        {"REALCUGAN_SE_UP2X_DENOISE2X", "realcugan/models-se", SrEngine::RealCUGAN, 2, 2, 18, "up2x-denoise2x"},
        {"REALCUGAN_SE_UP2X_DENOISE3X", "realcugan/models-se", SrEngine::RealCUGAN, 2, 3, 18, "up2x-denoise3x"},
        {"REALCUGAN_SE_UP3X", "realcugan/models-se", SrEngine::RealCUGAN, 3, -1, 14, "up3x-no-denoise"},
        {"REALCUGAN_SE_UP3X_CONSERVATIVE", "realcugan/models-se", SrEngine::RealCUGAN, 3, -1, 14, "up3x-conservative"},
        {"REALCUGAN_SE_UP3X_DENOISE3X", "realcugan/models-se", SrEngine::RealCUGAN, 3, 3, 14, "up3x-denoise3x"},
        {"REALCUGAN_SE_UP4X", "realcugan/models-se", SrEngine::RealCUGAN, 4, -1, 19, "up4x-no-denoise"},
        {"REALCUGAN_SE_UP4X_CONSERVATIVE", "realcugan/models-se", SrEngine::RealCUGAN, 4, -1, 19, "up4x-conservative"},
        {"REALCUGAN_SE_UP4X_DENOISE3X", "realcugan/models-se", SrEngine::RealCUGAN, 4, 3, 19, "up4x-denoise3x"},

        // Real-CUGAN NOSE
        {"REALCUGAN_NOSE_UP2X_DENOISE", "realcugan/models-nose", SrEngine::RealCUGAN, 2, 0, 18, "up2x-no-denoise"},

        // RealSR
        {"REALSR_DF2K_UP4X", "realsr/models-DF2K", SrEngine::RealSR, 4, -1, 10, "x4"},

        // Real-ESRGAN
        {"REALESRGAN_ANIMAVIDEOV3_UP2X", "realesrgan", SrEngine::RealESRGAN, 2, -1, 10, "realesr-animevideov3-x2"},
        {"REALESRGAN_ANIMAVIDEOV3_UP3X", "realesrgan", SrEngine::RealESRGAN, 3, -1, 10, "realesr-animevideov3-x3"},
        {"REALESRGAN_ANIMAVIDEOV3_UP4X", "realesrgan", SrEngine::RealESRGAN, 4, -1, 10, "realesr-animevideov3-x4"},
        {"REALESRGAN_X4PLUS_UP4X", "realesrgan", SrEngine::RealESRGAN, 4, -1, 10, "realesrgan-x4plus"},
        {"REALESRGAN_X4PLUSANIME_UP4X", "realesrgan", SrEngine::RealESRGAN, 4, -1, 10, "realesrgan-x4plus-anime"},
        
        // apisr
        {"APISR_RRDB_UP2X", "apisr", SrEngine::RealESRGAN, 2, -1, 10, "2x_APISR_RRDB_GAN_generator"},
        {"APISR_RRDB_UP4X", "apisr", SrEngine::RealESRGAN, 4, -1, 10, "4x_APISR_RRDB_GAN_generator"},
        
        // ClearReality
        {"CLEAR_REALITY_V1_SOFT_UP4X", "ClearReality", SrEngine::RealESRGAN, 4, -1, 10, "4x-ClearRealityV1_Soft-fp16"},
        {"CLEAR_REALITY_V1_UP4X", "ClearReality", SrEngine::RealESRGAN, 4, -1, 10, "4x-ClearRealityV1-fp16"},

        // Ani4K
        {"ANI4KV2_G6I2_COMPACT_UP2X", "ani4k", SrEngine::RealESRGAN, 2, -1, 10, "2x_Ani4Kv2_G6i2_Compact_107500"},
        {"ANI4KV2_G6I2_ULTRACOMPACT_UP2X", "ani4k", SrEngine::RealESRGAN, 2, -1, 10, "2x_Ani4Kv2_G6i2_UltraCompact_105K"},

        // Nomos
        {"NOMOS8K_SPAN_OTF_WEAK_UP4X", "nomos", SrEngine::RealESRGAN, 4, -1, 10, "4xNomos8k_span_otf_weak_fp16"},
        {"NOMOS8K_SPAN_OTF_MEDIUM_UP4X", "nomos", SrEngine::RealESRGAN, 4, -1, 10, "4xNomos8k_span_otf_medium_fp16"},
        {"NOMOS8K_SPAN_OTF_STRONG_UP4X", "nomos", SrEngine::RealESRGAN, 4, -1, 10, "4xNomos8k_span_otf_strong_fp16"},
        {"NOMOS8K_SC_UP4X", "nomos", SrEngine::RealESRGAN, 4, -1, 10, "4xNomos8kSC_fp16"},
        {"NOMOS_WEBPHOTO_ESRGAN_UP4X", "nomos", SrEngine::RealESRGAN, 4, -1, 10, "4xNomosWebPhoto_esrgan_fp16"},

        // JaNai (AnimeJaNai / IllustrationJaNai / MangaJaNai)
        {"ANIMEJANAI_HD_V3_COMPACT_UP2X", "janai/Anime", SrEngine::RealESRGAN, 2, -1, 10, "2x_AnimeJaNai_HD_V3_Compact"},
        {"ANIMEJANAI_HD_V3_ULTRACOMPACT_UP2X", "janai/Anime", SrEngine::RealESRGAN, 2, -1, 10, "2x_AnimeJaNai_HD_V3_UltraCompact"},
        {"ANIMEJANAI_HD_V3_SUPERULTRACOMPACT_UP2X", "janai/Anime", SrEngine::RealESRGAN, 2, -1, 10, "2x_AnimeJaNai_HD_V3_SuperUltraCompact"},
        {"ANIMEJANAI_HD_V3SHARP1_COMPACT_UP2X", "janai/Anime", SrEngine::RealESRGAN, 2, -1, 10, "2x_AnimeJaNai_HD_V3Sharp1_Compact"},
        {"ANIMEJANAI_HD_V3SHARP1_ULTRACOMPACT_UP2X", "janai/Anime", SrEngine::RealESRGAN, 2, -1, 10, "2x_AnimeJaNai_HD_V3Sharp1_UltraCompact"},
        {"ANIMEJANAI_HD_V3SHARP1_SUPERULTRACOMPACT_UP2X", "janai/Anime", SrEngine::RealESRGAN, 2, -1, 10, "2x_AnimeJaNai_HD_V3Sharp1_SuperUltraCompact"},
        {"ANIMEJANAI_SD_V1BETA34_COMPACT_UP2X", "janai/Anime", SrEngine::RealESRGAN, 2, -1, 10, "2x_AnimeJaNai_SD_V1beta34_Compact"},
        {"ILLUSTRATIONJANAI_V1_ESRGAN_UP2X", "janai/Illustration", SrEngine::RealESRGAN, 2, -1, 10, "2x_IllustrationJaNai_V1_ESRGAN_120k"},
        {"ILLUSTRATIONJANAI_V1_ESRGAN_UP4X", "janai/Illustration", SrEngine::RealESRGAN, 4, -1, 10, "4x_IllustrationJaNai_V1_ESRGAN_135k"},
        {"ILLUSTRATIONJANAI_V3DENOISE_SPAN_S_UP2X", "janai/Illustration", SrEngine::RealESRGAN, 2, -1, 10, "2x_IllustrationJaNai_V3denoise_SPAN_S_30k_fp16"},
        {"ILLUSTRATIONJANAI_V3DETAIL_SPAN_S_UP2X", "janai/Illustration", SrEngine::RealESRGAN, 2, -1, 10, "2x_IllustrationJaNai_V3detail_SPAN_S_40k_fp16"},
        {"MANGAJANAI_1200P_V1_ESRGAN_UP2X", "janai/Manga", SrEngine::RealESRGAN, 2, -1, 10, "2x_MangaJaNai_1200p_V1_ESRGAN_70k"},
        {"MANGAJANAI_1300P_V1_ESRGAN_UP2X", "janai/Manga", SrEngine::RealESRGAN, 2, -1, 10, "2x_MangaJaNai_1300p_V1_ESRGAN_75k"},
        {"MANGAJANAI_1400P_V1_ESRGAN_UP2X", "janai/Manga", SrEngine::RealESRGAN, 2, -1, 10, "2x_MangaJaNai_1400p_V1_ESRGAN_70k"},
        {"MANGAJANAI_1500P_V1_ESRGAN_UP2X", "janai/Manga", SrEngine::RealESRGAN, 2, -1, 10, "2x_MangaJaNai_1500p_V1_ESRGAN_90k"},
        {"MANGAJANAI_1600P_V1_ESRGAN_UP2X", "janai/Manga", SrEngine::RealESRGAN, 2, -1, 10, "2x_MangaJaNai_1600p_V1_ESRGAN_90k"},
        {"MANGAJANAI_1920P_V1_ESRGAN_UP2X", "janai/Manga", SrEngine::RealESRGAN, 2, -1, 10, "2x_MangaJaNai_1920p_V1_ESRGAN_70k"},
        {"MANGAJANAI_2048P_V1_ESRGAN_UP2X", "janai/Manga", SrEngine::RealESRGAN, 2, -1, 10, "2x_MangaJaNai_2048p_V1_ESRGAN_95k"},
        {"MANGAJANAI_1200P_V1_ESRGAN_UP4X", "janai/Manga", SrEngine::RealESRGAN, 4, -1, 10, "4x_MangaJaNai_1200p_V1_ESRGAN_70k"},
        {"MANGAJANAI_1300P_V1_ESRGAN_UP4X", "janai/Manga", SrEngine::RealESRGAN, 4, -1, 10, "4x_MangaJaNai_1300p_V1_ESRGAN_75k"},
        {"MANGAJANAI_1400P_V1_ESRGAN_UP4X", "janai/Manga", SrEngine::RealESRGAN, 4, -1, 10, "4x_MangaJaNai_1400p_V1_ESRGAN_105k"},
        {"MANGAJANAI_1500P_V1_ESRGAN_UP4X", "janai/Manga", SrEngine::RealESRGAN, 4, -1, 10, "4x_MangaJaNai_1500p_V1_ESRGAN_105k"},
        {"MANGAJANAI_1600P_V1_ESRGAN_UP4X", "janai/Manga", SrEngine::RealESRGAN, 4, -1, 10, "4x_MangaJaNai_1600p_V1_ESRGAN_70k"},
        {"MANGAJANAI_1920P_V1_ESRGAN_UP4X", "janai/Manga", SrEngine::RealESRGAN, 4, -1, 10, "4x_MangaJaNai_1920p_V1_ESRGAN_105k"},
        {"MANGAJANAI_2048P_V1_ESRGAN_UP4X", "janai/Manga", SrEngine::RealESRGAN, 4, -1, 10, "4x_MangaJaNai_2048p_V1_ESRGAN_70k"},

        // Other (Anime / Manga / Photo)
        {"MODERN_SPANIMATION_V2_UP2X", "other/Anime", SrEngine::RealESRGAN, 2, -1, 10, "2x_ModernSpanimationV2-fp16"},
        {"ANIMESHARP_UP4X", "other/Anime", SrEngine::RealESRGAN, 4, -1, 10, "4x-AnimeSharp-fp16"},
        {"MANGA109_ATTEMPT_UP4X", "other/Manga", SrEngine::RealESRGAN, 4, -1, 10, "4x-Manga109Attempt-fp16"},
        {"ULTRASHARP_UP4X", "other/Photo", SrEngine::RealESRGAN, 4, -1, 10, "4x-UltraSharp-fp16"},
        {"REMACRI_UP4X", "other/Photo", SrEngine::RealESRGAN, 4, -1, 10, "4x_foolhardy_Remacri-fp16"},

        // NMKD
        {"NMKD_SIAX_UP4X", "NMKD", SrEngine::RealESRGAN, 4, -1, 10, "4x_NMKD-Siax_200k-fp16"},
        {"NMKD_SUPERSCALE_SP_UP4X", "NMKD", SrEngine::RealESRGAN, 4, -1, 10, "4x_NMKD-Superscale-SP_178000_G-fp16"},

    };

    const size_t count = sizeof(BuiltinModels) / sizeof(BuiltinModels[0]);
    RegisteredModels.reserve(count + 4);
    for (size_t i = 0; i < count; ++i)
    {
        const BuiltinModelEntry& m = BuiltinModels[i];
        sr_register_model_locked(m.name, m.modelDir, m.scale, m.prepadding, m.engine, m.noise, m.fileName, true);
    }

    // MangaJaNai auto height-routed models (midpoint buckets across 1200p..2048p)
    {
        std::vector<SrHeightModelRule> rules2x = {
            {1250, sr_find_model_index_by_name_locked("MANGAJANAI_1200P_V1_ESRGAN_UP2X")},
            {1350, sr_find_model_index_by_name_locked("MANGAJANAI_1300P_V1_ESRGAN_UP2X")},
            {1450, sr_find_model_index_by_name_locked("MANGAJANAI_1400P_V1_ESRGAN_UP2X")},
            {1550, sr_find_model_index_by_name_locked("MANGAJANAI_1500P_V1_ESRGAN_UP2X")},
            {1760, sr_find_model_index_by_name_locked("MANGAJANAI_1600P_V1_ESRGAN_UP2X")},
            {1984, sr_find_model_index_by_name_locked("MANGAJANAI_1920P_V1_ESRGAN_UP2X")},
            {0,    sr_find_model_index_by_name_locked("MANGAJANAI_2048P_V1_ESRGAN_UP2X")},
        };
        int mangaAuto2x = sr_register_auto_model_locked("MANGAJANAI_AUTO_UP2X", "janai", 2, 10, SrEngine::RealESRGAN, rules2x, true);

        std::vector<SrHeightModelRule> rules4x = {
            {1250, sr_find_model_index_by_name_locked("MANGAJANAI_1200P_V1_ESRGAN_UP4X")},
            {1350, sr_find_model_index_by_name_locked("MANGAJANAI_1300P_V1_ESRGAN_UP4X")},
            {1450, sr_find_model_index_by_name_locked("MANGAJANAI_1400P_V1_ESRGAN_UP4X")},
            {1550, sr_find_model_index_by_name_locked("MANGAJANAI_1500P_V1_ESRGAN_UP4X")},
            {1760, sr_find_model_index_by_name_locked("MANGAJANAI_1600P_V1_ESRGAN_UP4X")},
            {1984, sr_find_model_index_by_name_locked("MANGAJANAI_1920P_V1_ESRGAN_UP4X")},
            {0,    sr_find_model_index_by_name_locked("MANGAJANAI_2048P_V1_ESRGAN_UP4X")},
        };
        int mangaAuto4x = sr_register_auto_model_locked("MANGAJANAI_AUTO_UP4X", "janai", 4, 10, SrEngine::RealESRGAN, rules4x, true);

        // JaNai auto color/grayscale routers: color -> IllustrationJaNai V1 ESRGAN, grayscale -> MangaJaNai Auto
        sr_register_color_auto_model_locked(
            "JANAI_AUTO_ESRGAN_UP2X",
            "janai",
            2,
            10,
            SrEngine::RealESRGAN,
            sr_find_model_index_by_name_locked("ILLUSTRATIONJANAI_V1_ESRGAN_UP2X"),
            mangaAuto2x,
            true);

        sr_register_color_auto_model_locked(
            "JANAI_AUTO_ESRGAN_UP4X",
            "janai",
            4,
            10,
            SrEngine::RealESRGAN,
            sr_find_model_index_by_name_locked("ILLUSTRATIONJANAI_V1_ESRGAN_UP4X"),
            mangaAuto4x,
            true);
    }
}

void sr_init_builtin_models()
{
    std::lock_guard<std::mutex> lock(g_load_model);
    ensure_builtin_models_registered_locked();
}

int sr_register_model(
    const char* modelName,
    const char* modelDir,
    int scale,
    int prepadding,
    SrEngine engine,
    int noise,
    const char* fileName,
    bool isBuiltin)
{
    if (!modelName || modelName[0] == '\0')
    {
        sr_set_error("invalid modelName");
        return -1;
    }
    if (scale < 1 || scale > 4)
    {
        sr_set_error("invalid scale, must be 1, 2, 3, or 4");
        return -1;
    }
    if (prepadding < -1)
    {
        sr_set_error("invalid prepadding");
        return -1;
    }

    std::lock_guard<std::mutex> lock(g_load_model);
    ensure_builtin_models_registered_locked();
    return sr_register_model_locked(modelName, modelDir, scale, prepadding, engine, noise, fileName, isBuiltin);
}

std::vector<SrModelInfo> sr_get_model_list()
{
    std::lock_guard<std::mutex> lock(g_load_model);
    ensure_builtin_models_registered_locked();
    return RegisteredModels;
}

std::string sr_get_model_name(int initModel)
{
    int modelKey = sr_model_index_to_key(initModel);
    if (modelKey < 0)
        return std::string();
    std::lock_guard<std::mutex> lock(g_load_model);
    ensure_builtin_models_registered_locked();
    if (modelKey < static_cast<int>(RegisteredModels.size()))
    {
        if (sr_is_tta_model_index(initModel))
        {
            return RegisteredModels[modelKey].name + "_TTA";
        }
        return RegisteredModels[modelKey].name;
    }
    return std::string();
}

int sr_resolve_model_index(int initModel, int inHeight, bool isGrayscale)
{
    if (initModel < 1)
        return initModel;
    std::lock_guard<std::mutex> lock(g_load_model);
    ensure_builtin_models_registered_locked();
    return sr_resolve_model_index_locked(initModel, inHeight, isGrayscale);
}

int sr_init()
{
#if _WIN32
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
#endif
    IsExitFlag = false;
    return ncnn::create_gpu_instance();
}

int sr_get_path_size()
{
#if _WIN32
    return wcslen(GlobalModelPath);
#else
    return strlen(GlobalModelPath);
#endif
}

int sr_init_default_path(const SrChar* modelPath2)
{
#if _WIN32
    if (modelPath2)
    {
        memset(DefaultModelPath, 0, sizeof(DefaultModelPath));
        wcsncpy(DefaultModelPath, modelPath2, 1023);
        DefaultModelPath[1023] = L'\0';
    }
#else
    if (modelPath2)
    {
        memset(DefaultModelPath, 0, sizeof(DefaultModelPath));
        strncpy(DefaultModelPath, modelPath2, 1023);
        DefaultModelPath[1023] = '\0';
    }
#endif
    return 0;
}

int sr_init_path(const SrChar* modelPath2)
{
#if _WIN32
    if (modelPath2)
    {
        memset(GlobalModelPath, 0, sizeof(GlobalModelPath));
        wcsncpy(GlobalModelPath, modelPath2, 1023);
        GlobalModelPath[1023] = L'\0';
    }
#else
    if (modelPath2)
    {
        memset(GlobalModelPath, 0, sizeof(GlobalModelPath));
        strncpy(GlobalModelPath, modelPath2, 1023);
        GlobalModelPath[1023] = '\0';
    }
#endif
    return 0;
}

int sr_set_thread_num(int decodeThreadNum, int procThreadNum, int encodeThreadNum) {
    if (decodeThreadNum < 0 || decodeThreadNum > 128 || procThreadNum < 0 || procThreadNum > 128 || encodeThreadNum < 0 || encodeThreadNum > 128) 
    { 
        sr_set_error("invalid thread num params");
        return -1; 
    };
    TotalJobsProc = procThreadNum;
    TotalJobsDecode = decodeThreadNum;
    TotalJobsEncode = encodeThreadNum;
    return 0;
}


int sr_init_set(int gpuId2, int cpuNum)
{
    if (cpuNum < 0 || cpuNum > 128) 
    { 
        sr_set_error("invalid cpu num params");
        return -1; 
    };

    int jobs_proc = cpuNum;

    //if (gpuId2 == 0) gpuId2 = ncnn::get_default_gpu_index();
    int cpu_count = std::max(1, ncnn::get_cpu_count());
    int gpu_count = ncnn::get_gpu_count();
    if (gpu_count == 0) gpuId2 = -1;

    if (gpuId2 < -1 || gpuId2 >= gpu_count)
    {
        sr_set_error("invalid gpu device index params");
        return -1;
    }
    
    // std::signal(SIGINT, signal_handler);

    if (TotalJobsDecode <= 0) { TotalJobsDecode = 1; }
    if (TotalJobsEncode <= 0) { TotalJobsEncode = 1; }

    if (gpuId2 == -1)
    {
        jobs_proc = std::min(jobs_proc, cpu_count);
        if (jobs_proc <= 0) { jobs_proc = std::max(1, cpu_count / 2); }
        NumThreads = jobs_proc;
        if (TotalJobsProc <= 0) { TotalJobsProc = 1; }
    }
    else
    {
        int gpu_queue_count = ncnn::get_gpu_info(gpuId2).compute_queue_count();
        if (TotalJobsProc <= 0) { TotalJobsProc = 1; }
        NumThreads = 1;
    }
    sr_init_builtin_models();
    int modelLen = static_cast<int>(sr_get_model_list().size());
    sr_printf(stdout, "[SR_VULKAN] init thread num, decode:%d, proc:%d, encode:%d, model num:%d\n", TotalJobsDecode, TotalJobsProc, TotalJobsEncode, modelLen);

    IsExitFlag = false;
    GpuId = gpuId2;
    clear_shared_models();

    // waifu2x proc
    ProcThreads.resize(TotalJobsProc);
    {

        for (int j = 0; j < TotalJobsDecode; j++)
        {
            ncnn::Thread* save_thread = new ncnn::Thread(sr_decode);
            OtherThreads.push_back(save_thread);
        }
        for (int j = 0; j < TotalJobsEncode; j++)
        {
            ncnn::Thread *load_thread = new ncnn::Thread(sr_encode);
            OtherThreads.push_back(load_thread);
        }

        int total_jobs_proc_id = 0;
        for (int j = 0; j < TotalJobsProc; j++)
        {
            LoadThreadParams* ltp = new LoadThreadParams();
            ltp->thread_id = j + 1;
            ProcThreads[total_jobs_proc_id++] = new ncnn::Thread(sr_proc, (void*)ltp);
        }
    }
    //sr_printf(stdout, "init success, threadNum:%d\n", TotalJobsProc);
    return 0;
}

int sr_check_init_model(int initModel, LoadThreadParams* ltp, std::shared_ptr<const SuperResolution>& outModel)
{
    std::lock_guard<std::mutex> lock(g_load_model);
    ensure_builtin_models_registered_locked();

    if (initModel < 1)
    {
        sr_set_error("invalid model index");
        return SrError::NotModel;
    }

    initModel = sr_resolve_model_index_locked(initModel, 0, false);
    int modelKey = sr_model_index_to_key(initModel);
    bool tta = sr_is_tta_model_index(initModel);

    if (modelKey < 0 || modelKey >= static_cast<int>(RegisteredModels.size()))
    {
        sr_set_error("invalid model index");
        return SrError::NotModel;
    }

    auto it = SharedModels.find(modelKey);
    if (it != SharedModels.end() && it->second.model)
    {
        SharedModelsLru.splice(SharedModelsLru.begin(), SharedModelsLru, it->second.lruIt);
        outModel = it->second.model;
        return 1;
    }

    const SrModelInfo& info = RegisteredModels[modelKey];
    sr_printf(stdout, "[SR_VULKAN] thread:%d, load model %s (file:%s, dir:%s, engine:%s, scale:%d, noise:%d), index:%d\n",
        ltp->thread_id, info.name.c_str(), info.fileName.c_str(), info.modelDir.c_str(),
        sr_engine_to_string(info.engine), info.scale, info.noise, modelKey);

    if (GpuId == -1 && !sr_engine_supports_cpu(info.engine))
    {
#if _WIN32
        sr_printf(stderr, L"[SR_VULKAN] RealESRGAN not support cpu model \n");
#else
        sr_printf(stderr, "[SR_VULKAN] RealESRGAN not support cpu model \n");
#endif
        sr_set_error("RealESRGAN not support cpu model");
        return SrError::NotSupport;
    }

    SrPath paramPath;
    SrPath binPath;
    sr_resolve_model_paths(info, paramPath, binPath);

#if _WIN32
    struct _stat buffer;
    if (_wstat(paramPath.c_str(), &buffer) != 0)
    {
        sr_printf(stderr, L"[SR_VULKAN] thread:%d, not found path %ls\n", ltp->thread_id, paramPath.c_str());
        sr_set_error("model param file not found");
        return SrError::NotModel;
    }
    if (_wstat(binPath.c_str(), &buffer) != 0)
    {
        sr_printf(stderr, L"[SR_VULKAN] thread:%d, not found path %ls\n", ltp->thread_id, binPath.c_str());
        sr_set_error("model bin file not found");
        return SrError::NotModel;
    }
#else
    struct stat buffer;
    if (stat(paramPath.c_str(), &buffer) != 0)
    {
        sr_printf(stderr, "[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, paramPath.c_str());
        sr_set_error("model param file not found");
        return SrError::NotModel;
    }
    if (stat(binPath.c_str(), &buffer) != 0)
    {
        sr_printf(stderr, "[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, binPath.c_str());
        sr_set_error("model bin file not found");
        return SrError::NotModel;
    }
#endif

    uint32_t heap_budget = (GpuId == -1) ? 4000 : ncnn::get_gpu_device(GpuId)->get_heap_budget();
    evict_shared_models_for_insert();

    std::unique_ptr<SuperResolution> model = sr_create_engine(info.engine, GpuId, tta, NumThreads, info.name.c_str());
    if (!model)
    {
        sr_set_error("unsupported model engine");
        return SrError::NotModel;
    }

    model->scale = info.scale;
    model->noise = info.noise;
    model->prepadding = (info.prepadding >= 0) ? info.prepadding : model->default_prepadding();
    model->tilesize = model->default_tilesize(GpuId, heap_budget);

    if (model->load(paramPath, binPath) != 0)
    {
        sr_set_error("failed to load model");
        return SrError::NotModel;
    }

    std::shared_ptr<const SuperResolution> sharedModel(model.release());
    insert_shared_model(modelKey, sharedModel);
    outModel = sharedModel;
    return 1;
}


int sr_addData(const unsigned char* data, unsigned int size, int callBack, int modelIndex, const char* format, unsigned long toW, unsigned long toH, float scale, int tileSize)
{
    Task v;
    AutoTaskId ++;
    v.id = AutoTaskId;
    v.fileDate = (void*)data;
    v.fileSize = size;
    v.callBack = callBack;
    v.modelIndex = modelIndex;
    v.toH = toH;
    v.toW = toW;
    v.scale = scale;
    v.tileSize = tileSize;
    v.webp_quality = GlobalWebpQuality;
    v.auto_transfom = GlobalAutoTransform;
    if ((toH <= 0 || toW <= 0) && scale <= 0)
    {
        if (v.fileDate)
        {
            free(v.fileDate);
            v.fileDate = NULL;
        }
        sr_set_error("invalid scale params");
        return -1;
    }

    if (format) v.save_format = format;
    
    transform(v.save_format.begin(), v.save_format.end(), v.save_format.begin(), ::tolower);
    if (v.save_format.length() == 0 || !v.save_format.compare("jpg") || !v.save_format.compare("jpeg") || 
    !v.save_format.compare("png") || !v.save_format.compare("webp") || !v.save_format.compare("jpg") || 
    !v.save_format.compare("bmp") || !v.save_format.compare("apng") || !v.save_format.compare("jxl"))
    {
        Todecode.put(v);
        return v.id;
    }

    if (v.fileDate)
    {
        free(v.fileDate);
        v.fileDate = NULL;
    }
    sr_set_error("invalid pictrue format");
    return -1;
}

int sr_convert(const unsigned char* data, unsigned int size, const char* format, unsigned long toW, unsigned long toH, void*& out, unsigned long& outSize)
{
    Task v;
    AutoTaskId ++;
    bool isSuc = false;
    v.id = AutoTaskId;
    v.fileDate = (void*)data;
    v.fileSize = size;
    v.toH = toH;
    v.toW = toW;
    v.webp_quality = GlobalWebpQuality;
    v.auto_transfom = GlobalAutoTransform;
    if (format) v.save_format = format;
    
    transform(v.save_format.begin(), v.save_format.end(), v.save_format.begin(), ::tolower);
    if (v.save_format.length() == 0 || !v.save_format.compare("jpg") || !v.save_format.compare("jpeg") || 
    !v.save_format.compare("png") || !v.save_format.compare("webp") || !v.save_format.compare("jpg") || 
    !v.save_format.compare("bmp") || !v.save_format.compare("apng") || !v.save_format.compare("jxl"))
    {
        
        isSuc = to_load(v);
        if (v.fileDate) {
            free(v.fileDate);
            v.fileDate = NULL;
        }
        if (! isSuc) {
            sr_set_error("decode pictrue error");            
            return -1;
        }
        v.outImage = std::move(v.inImage);
        v.inImage.clear();

        isSuc = to_save(v);
        v.clear_in_image();
        v.clear_out_image();
        if (!isSuc) {
            if (v.out)
            {
                free(v.out);
                v.out = NULL;
            }
            sr_set_error(v.err.c_str());
            return -1;
        }
        out = v.out;
        outSize = v.outSize;
        return 1;
    }

    if (v.fileDate)
    {
        free(v.fileDate);
        v.fileDate = NULL;
    }
    sr_set_error("invalid pictrue format");
    return -1;
}

int sr_stop()
{
    sr_clear();
    {
        IsExitFlag = true;
        Task end;
        end.id = -233;
        for (int i = 0; i < TotalJobsDecode; i++)
        {
            Todecode.put(end);
        }
        for (size_t i = 0; i < ProcThreads.size(); i++)
        {
            Toproc.put(end);
        }
        for (int i = 0; i < TotalJobsEncode; i++)
        {
            Toencode.put(end);
        }

        Toproc.broadcast();
        Tosave.broadcast();
        Toencode.broadcast();
        Todecode.broadcast();
        //ncnn::Thread t = ncnn::Thread(sr_to_stop);
        std::thread(sr_to_stop, nullptr).detach();
    }
    return 0;
}

int sr_clear()
{   
    Toencode.clear();
    Toproc.clear();
    Todecode.clear();
    Tosave.clear();
    return 0;
}

int sr_set_debug(bool isdebug)
{
    IsDebug = isdebug;
    return 0;
}

int sr_set_webp_quality(int webp_quality)
{
    GlobalWebpQuality = webp_quality;
    return 0;
}

int sr_set_auto_transform(bool isAutoTransform)
{
    GlobalAutoTransform = isAutoTransform;
    return 0;
}

int sr_set_realcugan_syncgap(int syncgap)
{
    RealcuganSyncgap = syncgap;
    return 0;
}

int sr_remove_wait(std::set<int>& taskIds)
{
    Todecode.remove(taskIds);
    Toproc.remove(taskIds);
    return 0;
}

int sr_remove(std::set<int> &taskIds)
{
    Toencode.remove(taskIds);
    Toproc.remove(taskIds);
    Todecode.remove(taskIds);
    Tosave.remove(taskIds);
    return 0;
}

int sr_printf(void* p, const char* fmt, ...)
{
    if (IsDebug) {
        FILE* f = (FILE*)p;
        va_list vargs;
        int result;
        va_start(vargs, fmt);
        result = vfprintf(f, fmt, vargs);
        va_end(vargs);
        return result;
    }
        return 0;
}

int sr_printf(void* p, const wchar_t* fmt, ...)
{
    if (IsDebug) {
        FILE* f = (FILE*)p;
        va_list vargs;
        int result;
        va_start(vargs, fmt);
        result = vfwprintf(f, fmt, vargs);
        va_end(vargs);
        return result;
    }
    return 0;
}

void sr_set_error(const char* err)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    ErrMsg = err;
}

std::string sr_get_error()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return ErrMsg;
}

void signal_handler(int signum) {
    /*if (signum == SIGINT) {
        IsExitFlag = true;
        Toencode.broadcast();
        Toproc.broadcast();
        Todecode.broadcast();
        Tosave.broadcast();
    }*/
}
