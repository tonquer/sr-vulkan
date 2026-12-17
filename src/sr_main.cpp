#include "sr_main.h"
#include "other_image.h"

//#endif // _WIN32

#include <cmath>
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

struct CustomModelInfo
{
    std::string modelName;
    std::string modelDir;
    int scale = 4;
    int prepadding = 10;
};
static std::map<int, CustomModelInfo> CustomModels;
static int NextCustomModelKey = static_cast<int>(sizeof(AllModel) / sizeof(AllModel[0]));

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
    int modelKey = modelIndex / 2;
    const int builtinCount = static_cast<int>(sizeof(AllModel) / sizeof(AllModel[0]));
    if (modelKey < builtinCount)
        return true;
    std::lock_guard<std::mutex> lock(g_load_model);
    return CustomModels.find(modelKey) != CustomModels.end();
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
        std::shared_ptr<const SuperResolution> waifu2x;
        int sts = sr_check_init_model(v.modelIndex, ltp, waifu2x);
        if (sts < 0 || !waifu2x)
        {
            v.err = sr_get_error();
            v.isSuc = false;
            Tosave.put(v);
            continue;
        }

        bool tta = (v.modelIndex % 2 == 1);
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

int waifu2x_addModel(const SrChar* name, int scale2, int noise2, int tta_mode, int num_threads, int modelKey, LoadThreadParams* ltp, std::shared_ptr<const SuperResolution>& outModel)
{

    SrChar parampath[1024];
    SrChar modelpath[1024];
    if (sr_get_path_size() == 0)
    {
#if _WIN32
        swprintf(parampath, 1024, L"%s/../sr_vulkan_model_waifu2x/models/%s.param", DefaultModelPath, name);
        swprintf(modelpath, 1024, L"%s/../sr_vulkan_model_waifu2x/models/%s.bin", DefaultModelPath, name);
#else
        snprintf(parampath, sizeof(parampath), "%s/../sr_vulkan_model_waifu2x/models/%s.param", DefaultModelPath, name);
        snprintf(modelpath, sizeof(modelpath), "%s/../sr_vulkan_model_waifu2x/models/%s.bin", DefaultModelPath, name);
#endif
    } else {
#if _WIN32
        swprintf(parampath, 1024, L"%s/waifu2x/%s.param", GlobalModelPath, name);
        swprintf(modelpath, 1024, L"%s/waifu2x/%s.bin", GlobalModelPath, name);
#else
        snprintf(parampath, sizeof(parampath), "%s/waifu2x/%s.param", GlobalModelPath, name);
        snprintf(modelpath, sizeof(modelpath), "%s/waifu2x/%s.bin", GlobalModelPath, name);
#endif
    }


    int prepadding = 18;
    int tilesize = 0;
    uint32_t heap_budget;
    if (GpuId == -1) heap_budget = 4000;
    else heap_budget = ncnn::get_gpu_device(GpuId)->get_heap_budget();
#if WIN32
    if (!wcsncmp(name, L"WAIFU2X_CUNET", 13))
#else
    if (!strncmp(name, "WAIFU2X_CUNET", 13))
#endif
    {
        if (noise2 == -1)
        {
            prepadding = 18;
        }
        else if (scale2 == 1)
        {
            prepadding = 28;
        }
        else if (scale2 == 2)
        {
            prepadding = 18;
        }
        if (heap_budget > 2600)
            tilesize = 400;
        else if (heap_budget > 740)
            tilesize = 200;
        else if (heap_budget > 250)
            tilesize = 100;
        else
            tilesize = 32;
    }

#if WIN32
    else if (!wcsncmp(name, L"WAIFU2X_ANIME", 13))
#else
    else if (!strncmp(name, "WAIFU2X_ANIME", 13))
#endif
    {
        prepadding = 7;
        if (heap_budget > 1900)
            tilesize = 400;
        else if (heap_budget > 550)
            tilesize = 200;
        else if (heap_budget > 190)
            tilesize = 100;
        else
            tilesize = 32;
    }
#if WIN32
    else if (!wcsncmp(name, L"WAIFU2X_PHOTO", 13))
#else
    else if (!strncmp(name, "WAIFU2X_PHOTO", 13))
#endif
    {
        prepadding = 7;
        if (heap_budget > 1900)
            tilesize = 400;
        else if (heap_budget > 550)
            tilesize = 200;
        else if (heap_budget > 190)
            tilesize = 100;
        else
            tilesize = 32;
    }
    if (GpuId == -1) tilesize = 400;

#if _WIN32

    struct _stat buffer;
    if (_wstat((wchar_t *)parampath, &buffer) != 0)
    {
        sr_printf(stderr, L"[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, parampath);
        sr_printf(stderr, L"[SR_VULKAN] please use pip install sr_vulkan_model_waifu2x\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_waifu2x!");
        return SrError::NotModel;
    }
    if (_wstat((wchar_t *)modelpath, &buffer) != 0)
    {
        sr_printf(stderr, L"[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, modelpath);
        sr_printf(stderr, L"[SR_VULKAN] please use pip install sr_vulkan_model_waifu2x\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_waifu2x!");
        return SrError::NotModel;
    }
#else

    struct stat buffer;
    if (stat((char *)parampath, &buffer) != 0)
    {
        sr_printf(stderr, "[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, parampath);
        sr_printf(stderr, "[SR_VULKAN] please use pip install sr_vulkan_model_waifu2x\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_waifu2x!");
        return SrError::NotModel;
    }
    if (stat((char *)modelpath, &buffer) != 0)
    {
        sr_printf(stderr, "[SR_VULKAN] thread:%d, ot found path %s\n", ltp->thread_id, modelpath);
        sr_printf(stderr, "[SR_VULKAN] please use pip install sr_vulkan_model_waifu2x\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_waifu2x!");
        return SrError::NotModel;
    }
#endif

#if _WIN32
    //_bstr_t t1 = parampath;
    //std::wstring paramfullpath((wchar_t*)t1);

    //_bstr_t t2 = modelpath;
    //std::wstring modelfullpath((wchar_t*)t2);
    std::wstring paramfullpath(parampath);
    std::wstring modelfullpath(modelpath);

    _bstr_t b(name);
    const char* name2 = b;
#else
    std::string paramfullpath(parampath);
    std::string modelfullpath(modelpath);
    const char* name2 = name;
#endif
    evict_shared_models_for_insert();
    Waifu2x* waifu = new Waifu2x(GpuId, tta_mode, num_threads, name2);
    waifu->load(paramfullpath, modelfullpath);
    waifu->noise = noise2;
    waifu->scale = scale2;
    //if (GpuId == -1)
    //{
        // cpu only
        //tilesize = 4000;
    //}

    waifu->tilesize = tilesize;
    waifu->prepadding = prepadding;
    std::shared_ptr<const SuperResolution> sharedModel(waifu);
    insert_shared_model(modelKey, sharedModel);
    outModel = sharedModel;
    return 1;
}

int realcugan_addModel(const SrChar* name, int scale, int noise, int tta_mode, int num_threads, int modelKey, LoadThreadParams* ltp, std::shared_ptr<const SuperResolution>& outModel)
{
    SrChar parampath[1024];
    SrChar modelpath[1024];
    if (sr_get_path_size() == 0)
    {
#if _WIN32
        swprintf(parampath, 1024, L"%s/../sr_vulkan_model_realcugan/models/%s.param", DefaultModelPath, name);
        swprintf(modelpath, 1024, L"%s/../sr_vulkan_model_realcugan/models/%s.bin", DefaultModelPath, name);
#else
        snprintf(parampath, sizeof(parampath), "%s/../sr_vulkan_model_realcugan/models/%s.param", DefaultModelPath, name);
        snprintf(modelpath, sizeof(modelpath), "%s/../sr_vulkan_model_realcugan/models/%s.bin", DefaultModelPath, name);
#endif
    } else {
#if _WIN32
        swprintf(parampath, 1024, L"%s/realcugan/%s.param", GlobalModelPath, name);
        swprintf(modelpath, 1024, L"%s/realcugan/%s.bin", GlobalModelPath, name);
#else
        snprintf(parampath, sizeof(parampath), "%s/realcugan/%s.param", GlobalModelPath, name);
        snprintf(modelpath, sizeof(modelpath), "%s/realcugan/%s.bin", GlobalModelPath, name);
#endif
    }
    int prepadding = 18;
    int tilesize = 400;
    uint32_t heap_budget;
    if (GpuId == -1) heap_budget = 4000;
    else heap_budget = ncnn::get_gpu_device(GpuId)->get_heap_budget();

#if _WIN32

    struct _stat buffer;
    if (_wstat((wchar_t*)parampath, &buffer) != 0)
    {
        sr_printf(stderr, L"[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, parampath);
        sr_printf(stderr, L"[SR_VULKAN] please use pip install sr_vulkan_model_realcugan\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_realcugan!");
        return SrError::NotModel;
    }
    if (_wstat((wchar_t*)modelpath, &buffer) != 0)
    {
        sr_printf(stderr, L"[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, modelpath);
        sr_printf(stderr, L"[SR_VULKAN] please use pip install sr_vulkan_model_realcugan\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_realcugan!");
        return SrError::NotModel;
    }
#else

    struct stat buffer;
    if (stat((char*)parampath, &buffer) != 0)
    {
        sr_printf(stderr, "[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, parampath);
        sr_printf(stderr, "[SR_VULKAN] please use pip install sr_vulkan_model_realcugan\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_realcugan!");
        return SrError::NotModel;
    }
    if (stat((char*)modelpath, &buffer) != 0)
    {
        sr_printf(stderr, "[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, modelpath);
        sr_printf(stderr, "[SR_VULKAN] please use pip install sr_vulkan_model_realcugan\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_realcugan!");
        return SrError::NotModel;
    }
#endif

#if _WIN32
    //_bstr_t t1 = parampath;
    //std::wstring paramfullpath((wchar_t*)t1);

    //_bstr_t t2 = modelpath;
    //std::wstring modelfullpath((wchar_t*)t2);
    std::wstring paramfullpath(parampath);
    std::wstring modelfullpath(modelpath);

    _bstr_t b(name);
    const char* name2 = b;
#else
    std::string paramfullpath(parampath);
    std::string modelfullpath(modelpath);
    const char* name2 = name;
#endif
    evict_shared_models_for_insert();
    RealCUGAN* waifu = new RealCUGAN(GpuId, tta_mode, num_threads, name2);
    waifu->scale = scale;
    waifu->noise = noise;
    waifu->load(paramfullpath, modelfullpath);
    if (scale == 2)
    {
        prepadding = 18;
        if (heap_budget > 1300)
            tilesize = 400;
        else if (heap_budget > 800)
            tilesize = 300;
        else if (heap_budget > 400)
            tilesize = 200;
        else if (heap_budget > 200)
            tilesize = 100;
        else
            tilesize = 32;
    }
    if (scale == 3)
    {
        prepadding = 14;
        if (heap_budget > 3300)
            tilesize = 400;
        else if (heap_budget > 1900)
            tilesize = 300;
        else if (heap_budget > 950)
            tilesize = 200;
        else if (heap_budget > 320)
            tilesize = 100;
        else
            tilesize = 32;
    }
    if (scale == 4)
    {
        prepadding = 19;
        if (heap_budget > 1690)
            tilesize = 400;
        else if (heap_budget > 980)
            tilesize = 300;
        else if (heap_budget > 530)
            tilesize = 200;
        else if (heap_budget > 240)
            tilesize = 100;
        else
            tilesize = 32;
    }
    if (GpuId == -1) tilesize = 400;
    //if (GpuId == -1)
    //{
        // cpu only
        //tilesize = 4000;
    //}

    waifu->tilesize = tilesize;
    waifu->prepadding = prepadding;
    waifu->syncgap = RealcuganSyncgap;
    std::shared_ptr<const SuperResolution> sharedModel(waifu);
    insert_shared_model(modelKey, sharedModel);
    outModel = sharedModel;
    return 1;
}

int realsr_addModel(const SrChar* name, int scale, int noise, int tta_mode, int num_threads, int modelKey, LoadThreadParams* ltp, std::shared_ptr<const SuperResolution>& outModel)
{

    SrChar parampath[1024];
    SrChar modelpath[1024];
    if (sr_get_path_size() == 0)
    {
#if _WIN32
        swprintf(parampath, 1024, L"%s/../sr_vulkan_model_realsr/models/%s.param", DefaultModelPath, name);
        swprintf(modelpath, 1024, L"%s/../sr_vulkan_model_realsr/models/%s.bin", DefaultModelPath, name);
#else
        snprintf(parampath, sizeof(parampath), "%s/../sr_vulkan_model_realsr/models/%s.param", DefaultModelPath, name);
        snprintf(modelpath, sizeof(modelpath), "%s/../sr_vulkan_model_realsr/models/%s.bin", DefaultModelPath, name);
#endif
    } else {
#if _WIN32
        swprintf(parampath, 1024, L"%s/realsr/%s.param", GlobalModelPath, name);
        swprintf(modelpath, 1024, L"%s/realsr/%s.bin", GlobalModelPath, name);
#else
        snprintf(parampath, sizeof(parampath), "%s/realsr/%s.param", GlobalModelPath, name);
        snprintf(modelpath, sizeof(modelpath), "%s/realsr/%s.bin", GlobalModelPath, name);
#endif
    }

    int prepadding = 10;
    int tilesize = 200;
    uint32_t heap_budget;
    if (GpuId == -1) heap_budget = 4000;
    else heap_budget = ncnn::get_gpu_device(GpuId)->get_heap_budget();

#if _WIN32

    struct _stat buffer;
    if (_wstat((wchar_t*)parampath, &buffer) != 0)
    {
        sr_printf(stderr, L"[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, parampath);
        sr_printf(stderr, L"[SR_VULKAN] please use pip install sr_vulkan_model_realsr\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_realsr!");
        return SrError::NotModel;
    }
    if (_wstat((wchar_t*)modelpath, &buffer) != 0)
    {
        sr_printf(stderr, L"[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, modelpath);
        sr_printf(stderr, L"[SR_VULKAN] please use pip install sr_vulkan_model_realsr\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_realsr!");
        return SrError::NotModel;
    }
#else

    struct stat buffer;
    if (stat((char*)parampath, &buffer) != 0)
    {
        sr_printf(stderr, "[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, parampath);
        sr_printf(stderr, "[SR_VULKAN] please use pip install sr_vulkan_model_realsr\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_realsr!");
        return SrError::NotModel;
    }
    if (stat((char*)modelpath, &buffer) != 0)
    {
        sr_printf(stderr, "[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, modelpath);
        sr_printf(stderr, "[SR_VULKAN] please use pip install sr_vulkan_model_realsr\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_realsr!");
        return SrError::NotModel;
    }
#endif

#if _WIN32
    //_bstr_t t1 = parampath;
    //std::wstring paramfullpath((wchar_t*)t1);

    //_bstr_t t2 = modelpath;
    //std::wstring modelfullpath((wchar_t*)t2);
    std::wstring paramfullpath(parampath);
    std::wstring modelfullpath(modelpath);

    _bstr_t b(name);
    const char* name2 = b;
#else
    std::string paramfullpath(parampath);
    std::string modelfullpath(modelpath);
    const char* name2 = name;
#endif
    evict_shared_models_for_insert();
    RealSR* waifu = new RealSR(GpuId, tta_mode, num_threads, name2);
    waifu->load(paramfullpath, modelfullpath);
    waifu->scale = scale;
    waifu->noise = noise;
    {
        if (heap_budget > 1900)
            tilesize = 200;
        else if (heap_budget > 550)
            tilesize = 100;
        else if (heap_budget > 190)
            tilesize = 64;
        else
            tilesize = 32;
    }
    if (GpuId == -1) tilesize = 200;
    //if (GpuId == -1)
    //{
        // cpu only
        //tilesize = 4000;
    //}

    waifu->tilesize = tilesize;
    waifu->prepadding = prepadding;
    std::shared_ptr<const SuperResolution> sharedModel(waifu);
    insert_shared_model(modelKey, sharedModel);
    outModel = sharedModel;
    return 1;
}

int realesrgan_addModel(const SrChar* name, int scale, int noise, int tta_mode, int num_threads, int modelKey, LoadThreadParams* ltp, std::shared_ptr<const SuperResolution>& outModel)
{

    SrChar parampath[1024];
    SrChar modelpath[1024];
    if (sr_get_path_size() == 0)
    {
#if _WIN32
        swprintf(parampath, 1024, L"%s/../sr_vulkan_model_realesrgan/models/%s.param", DefaultModelPath, name);
        swprintf(modelpath, 1024, L"%s/../sr_vulkan_model_realesrgan/models/%s.bin", DefaultModelPath, name);
#else
        snprintf(parampath, sizeof(parampath), "%s/../sr_vulkan_model_realesrgan/models/%s.param", DefaultModelPath, name);
        snprintf(modelpath, sizeof(modelpath), "%s/../sr_vulkan_model_realesrgan/models/%s.bin", DefaultModelPath, name);
#endif
    } else {
#if _WIN32
        swprintf(parampath, 1024, L"%s/realesrgan/%s.param", GlobalModelPath, name);
        swprintf(modelpath, 1024, L"%s/realesrgan/%s.bin", GlobalModelPath, name);
#else
        snprintf(parampath, sizeof(parampath), "%s/realesrgan/%s.param", GlobalModelPath, name);
        snprintf(modelpath, sizeof(modelpath), "%s/realesrgan/%s.bin", GlobalModelPath, name);
#endif
    }

    int prepadding = 10;
    int tilesize = 200;
    uint32_t heap_budget;
    if (GpuId == -1) heap_budget = 4000;
    else heap_budget = ncnn::get_gpu_device(GpuId)->get_heap_budget();

#if _WIN32

    struct _stat buffer;
    if (_wstat((wchar_t*)parampath, &buffer) != 0)
    {
        sr_printf(stderr, L"[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, parampath);
        sr_printf(stderr, L"[SR_VULKAN] please use pip install sr_vulkan_model_realesrgan\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_realesrgan!");
        return SrError::NotModel;
    }
    if (_wstat((wchar_t*)modelpath, &buffer) != 0)
    {
        sr_printf(stderr, L"[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, modelpath);
        sr_printf(stderr, L"[SR_VULKAN] please use pip install sr_vulkan_model_realesrgan\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_realesrgan!");
        return SrError::NotModel;
    }
#else

    struct stat buffer;
    if (stat((char*)parampath, &buffer) != 0)
    {
        sr_printf(stderr, "[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, parampath);
        sr_printf(stderr, "[SR_VULKAN] please use pip install sr_vulkan_model_realesrgan\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_realesrgan!");
        return SrError::NotModel;
    }
    if (stat((char*)modelpath, &buffer) != 0)
    {
        sr_printf(stderr, "[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, modelpath);
        sr_printf(stderr, "[SR_VULKAN] please use pip install sr_vulkan_model_realesrgan\n");
        sr_set_error("invalid model index, please use pip install sr_vulkan_model_realesrgan!");
        return SrError::NotModel;
    }
#endif

#if _WIN32
    //_bstr_t t1 = parampath;
    //std::wstring paramfullpath((wchar_t*)t1);

    //_bstr_t t2 = modelpath;
    //std::wstring modelfullpath((wchar_t*)t2);
    std::wstring paramfullpath(parampath);
    std::wstring modelfullpath(modelpath);

    _bstr_t b(name);
    const char* name2 = b;
#else
    std::string paramfullpath(parampath);
    std::string modelfullpath(modelpath);
    const char* name2 = name;
#endif
    evict_shared_models_for_insert();
    RealESRGAN* waifu = new RealESRGAN(GpuId, tta_mode, num_threads, name2);
    if (waifu->load(paramfullpath, modelfullpath) != 0)
    {
        delete waifu;
        sr_set_error("failed to load realesrgan model");
        return SrError::NotModel;
    }
    waifu->scale = scale;
    waifu->noise = noise;
    {
        if (heap_budget > 1900)
            tilesize = 200;
        else if (heap_budget > 550)
            tilesize = 100;
        else if (heap_budget > 190)
            tilesize = 64;
        else
            tilesize = 32;
    }
    if (GpuId == -1) tilesize = 200;
    //if (GpuId == -1)
    //{
        // cpu only
        //tilesize = 4000;
    //}

    waifu->tilesize = tilesize;
    waifu->prepadding = prepadding;
    std::shared_ptr<const SuperResolution> sharedModel(waifu);
    insert_shared_model(modelKey, sharedModel);
    outModel = sharedModel;
    return 1;
}

static int realesrgan_addCustomModel(const CustomModelInfo& info, bool tta_mode, int num_threads, int modelKey, LoadThreadParams* ltp, std::shared_ptr<const SuperResolution>& outModel)
{
#if _WIN32
    std::wstring wdir = utf8_to_wstring(info.modelDir);
    std::wstring wname = utf8_to_wstring(info.modelName);
    std::wstring baseDir = (sr_get_path_size() > 0) ? std::wstring(GlobalModelPath) : std::wstring(DefaultModelPath);
    std::wstring fullDir;
    bool isAbs = (!wdir.empty() && ((wdir.size() >= 2 && wdir[1] == L':') || wdir[0] == L'/' || wdir[0] == L'\\'));
    if (wdir.empty())
    {
        fullDir = baseDir;
    }
    else if (isAbs)
    {
        fullDir = wdir;
    }
    else
    {
        fullDir = baseDir + L"/" + wdir;
    }
    std::wstring paramfullpath = fullDir + L"/" + wname + L".param";
    std::wstring modelfullpath = fullDir + L"/" + wname + L".bin";

    struct _stat buffer;
    if (_wstat(paramfullpath.c_str(), &buffer) != 0)
    {
        sr_printf(stderr, L"[SR_VULKAN] thread:%d, not found path %ls\n", ltp->thread_id, paramfullpath.c_str());
        sr_set_error("custom model param file not found");
        return SrError::NotModel;
    }
    if (_wstat(modelfullpath.c_str(), &buffer) != 0)
    {
        sr_printf(stderr, L"[SR_VULKAN] thread:%d, not found path %ls\n", ltp->thread_id, modelfullpath.c_str());
        sr_set_error("custom model bin file not found");
        return SrError::NotModel;
    }
#else
    std::string baseDir = (sr_get_path_size() > 0) ? std::string(GlobalModelPath) : std::string(DefaultModelPath);
    std::string fullDir;
    bool isAbs = (!info.modelDir.empty() && info.modelDir[0] == '/');
    if (info.modelDir.empty())
    {
        fullDir = baseDir;
    }
    else if (isAbs)
    {
        fullDir = info.modelDir;
    }
    else
    {
        fullDir = baseDir + "/" + info.modelDir;
    }
    std::string paramfullpath = fullDir + "/" + info.modelName + ".param";
    std::string modelfullpath = fullDir + "/" + info.modelName + ".bin";

    struct stat buffer;
    if (stat(paramfullpath.c_str(), &buffer) != 0)
    {
        sr_printf(stderr, "[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, paramfullpath.c_str());
        sr_set_error("custom model param file not found");
        return SrError::NotModel;
    }
    if (stat(modelfullpath.c_str(), &buffer) != 0)
    {
        sr_printf(stderr, "[SR_VULKAN] thread:%d, not found path %s\n", ltp->thread_id, modelfullpath.c_str());
        sr_set_error("custom model bin file not found");
        return SrError::NotModel;
    }
#endif

    int tilesize = 200;
    uint32_t heap_budget;
    if (GpuId == -1) heap_budget = 4000;
    else heap_budget = ncnn::get_gpu_device(GpuId)->get_heap_budget();

    evict_shared_models_for_insert();
    RealESRGAN* model = new RealESRGAN(GpuId, tta_mode, num_threads, info.modelName.c_str());
    if (model->load(paramfullpath, modelfullpath) != 0)
    {
        delete model;
        sr_set_error("failed to load custom model");
        return SrError::NotModel;
    }
    model->scale = info.scale;
    model->noise = -1;
    if (heap_budget > 1900)
        tilesize = 200;
    else if (heap_budget > 550)
        tilesize = 100;
    else if (heap_budget > 190)
        tilesize = 64;
    else
        tilesize = 32;
    if (GpuId == -1) tilesize = 200;

    model->tilesize = tilesize;
    model->prepadding = info.prepadding;
    std::shared_ptr<const SuperResolution> sharedModel(model);
    insert_shared_model(modelKey, sharedModel);
    outModel = sharedModel;
    return 1;
}

int sr_register_model(const char* modelName, const char* modelDir, int scale, int prepadding)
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
    if (prepadding < 0)
    {
        sr_set_error("invalid prepadding");
        return -1;
    }

    std::string nameStr(modelName);
    std::string dirStr = modelDir ? std::string(modelDir) : std::string();

    std::lock_guard<std::mutex> lock(g_load_model);
    for (auto& kv : CustomModels)
    {
        if (kv.second.modelName == nameStr && kv.second.modelDir == dirStr)
        {
            if (kv.second.scale != scale || kv.second.prepadding != prepadding)
            {
                kv.second.scale = scale;
                kv.second.prepadding = prepadding;
                auto cached = SharedModels.find(kv.first);
                if (cached != SharedModels.end())
                {
                    SharedModelsLru.erase(cached->second.lruIt);
                    SharedModels.erase(cached);
                }
            }
            return kv.first * 2;
        }
    }

    int modelKey = NextCustomModelKey++;
    CustomModelInfo info;
    info.modelName = nameStr;
    info.modelDir = dirStr;
    info.scale = scale;
    info.prepadding = prepadding;
    CustomModels[modelKey] = info;
    return modelKey * 2;
}

std::string sr_get_model_name(int initModel)
{
    if (initModel < 0)
        return std::string();
    int modelKey = initModel / 2;
    const int builtinCount = static_cast<int>(sizeof(AllModel) / sizeof(AllModel[0]));
    if (modelKey < builtinCount)
    {
        return AllModel[modelKey];
    }
    std::lock_guard<std::mutex> lock(g_load_model);
    auto it = CustomModels.find(modelKey);
    if (it != CustomModels.end())
    {
        return it->second.modelName;
    }
    return std::string();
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
    int modelLen = sizeof(AllModel) / sizeof(AllModel[0]);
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
    if (initModel < 0)
    {
        sr_set_error("invalid model index");
        return SrError::NotModel;
    }

    const int builtinCount = static_cast<int>(sizeof(AllModel) / sizeof(AllModel[0]));
    int modelIndex = initModel / 2;
    bool tta = (initModel % 2 == 1);

    if (modelIndex >= builtinCount && CustomModels.find(modelIndex) == CustomModels.end())
    {
        sr_set_error("invalid model index");
        return SrError::NotModel;
    }

    auto it = SharedModels.find(modelIndex);
    if (it != SharedModels.end() && it->second.model)
    {
        SharedModelsLru.splice(SharedModelsLru.begin(), SharedModelsLru, it->second.lruIt);
        outModel = it->second.model;
        return 1;
    }

    if (modelIndex >= builtinCount)
    {
        const CustomModelInfo& info = CustomModels[modelIndex];
        sr_printf(stdout, "[SR_VULKAN] thread:%d, load custom model %s, dir:%s, scale:%d, index:%d\n",
            ltp->thread_id, info.modelName.c_str(), info.modelDir.c_str(), info.scale, modelIndex);
        if (GpuId == -1)
        {
#if _WIN32
            sr_printf(stderr, L"[SR_VULKAN] RealESRGAN not support cpu model \n");
#else
            sr_printf(stderr, "[SR_VULKAN] RealESRGAN not support cpu model \n");
#endif
            sr_set_error("RealESRGAN not support cpu model");
            return SrError::NotSupport;
        }
        return realesrgan_addCustomModel(info, tta, NumThreads, modelIndex, ltp, outModel);
    }

    int scale = 1;
    int noise = -1;
    const std::string& oldName = AllModel[modelIndex];
#if _WIN32
    std::wstring name(oldName.begin(), oldName.end());
    if (name.find(L"UP2X") != std::wstring::npos)
    {
        scale = 2;
    } else if(name.find(L"UP3X") != std::wstring::npos)
    {
        scale = 3;
    } else if (name.find(L"UP4X") != std::wstring::npos)
    {
        scale = 4;
    }

    if (name.find(L"DENOISE0X") != std::wstring::npos)
    {
        noise = 0;
    }
    else if (name.find(L"DENOISE1X") != std::wstring::npos)
    {
        noise = 1;
    }
    else if (name.find(L"DENOISE2X") != std::wstring::npos)
    {
        noise = 2;
    }
    else if (name.find(L"DENOISE3X") != std::wstring::npos)
    {
        noise = 3;
    }
#else
    const std::string& name = oldName;

    if (name.find("UP2X") != std::string::npos)
    {
        scale = 2;
    }
    else if (name.find("UP3X") != std::string::npos)
    {
        scale = 3;
    }
    else if (name.find("UP4X") != std::string::npos)
    {
        scale = 4;
    }

    if (name.find("DENOISE0X") != std::string::npos)
    {
        noise = 0;
    }
    else if (name.find("DENOISE1X") != std::string::npos)
    {
        noise = 1;
    }
    else if (name.find("DENOISE2X") != std::string::npos)
    {
        noise = 2;
    }
    else if (name.find("DENOISE3X") != std::string::npos)
    {
        noise = 3;
    }
#endif

    if (oldName.find("REALESRGAN") != std::string::npos)
    {
        sr_printf(stdout, "[SR_VULKAN] thread:%d, load model %s, index:%d\n", ltp->thread_id, oldName.c_str(), modelIndex);
        if (GpuId == -1)
        {
#if _WIN32
            sr_printf(stderr, L"[SR_VULKAN] RealESRGAN not support cpu model \n");
#else
            sr_printf(stderr, "[SR_VULKAN] RealESRGAN not support cpu model \n");
#endif
            sr_set_error("RealESRGAN not support cpu model");
            return SrError::NotSupport;
        }
        return realesrgan_addModel(name.c_str(), scale, noise, tta, NumThreads, modelIndex, ltp, outModel);
    }
    else if (oldName.find("REALSR") != std::string::npos)
    {
        sr_printf(stdout, "[SR_VULKAN] thread:%d, load model %s, index:%d\n", ltp->thread_id, oldName.c_str(), modelIndex);
        return realsr_addModel(name.c_str(), scale, noise, tta, NumThreads, modelIndex, ltp, outModel);
    }
    else if (oldName.find("REALCUGAN") != std::string::npos)
    {
        sr_printf(stdout, "[SR_VULKAN] thread:%d, load model %s, index:%d\n", ltp->thread_id, oldName.c_str(), modelIndex);
        return realcugan_addModel(name.c_str(), scale, noise, tta, NumThreads, modelIndex, ltp, outModel);
    }
    else if (oldName.find("WAIFU2X") != std::string::npos)
    {
        sr_printf(stdout, "[SR_VULKAN] thread:%d, load model %s, index:%d\n", ltp->thread_id, oldName.c_str(), modelIndex);
        return waifu2x_addModel(name.c_str(), scale, noise, tta, NumThreads, modelIndex, ltp, outModel);
    }

    sr_set_error("invalid model index");
    return SrError::NotModel;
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
