#include "sr_py.h"


PyMODINIT_FUNC
PyInit_sr_vulkan(void)
{
    return PyModuleDef_Init(&sr_vulkan_module);
}

static PyObject*
sr_py_init(PyObject* self, PyObject* args)
{
    if (IsInit)
    {
        return PyLong_FromLong(0);
    }
    int sts = sr_init();
    IsInit = true;
    return PyLong_FromLong(sts);
}

static PyObject*
sr_py_set_thread_num(PyObject* self, PyObject* args, PyObject* kwargs)
{
    if (!IsInit) return PyLong_FromLong(-1);  
    if (IsInitSet) return PyLong_FromLong(-1);  
    int  decodeNum = 0;
    int  procNum = 0;
    int  encodeNum = 0;
    char* kwarg_names[] = { (char*)"decodeNum",(char*)"procNum", (char*)"encodeNum", NULL };
    int sts;

    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "iii", kwarg_names, &decodeNum, &procNum, &encodeNum))
        return PyLong_FromLong(-2);
    sts = sr_set_thread_num(decodeNum, procNum, encodeNum);
    return PyLong_FromLong(sts);
}

static PyObject*
sr_py_init_set(PyObject* self, PyObject* args, PyObject* kwargs)
{
    if (!IsInit) return PyLong_FromLong(-1);
    if (IsInitSet) return PyLong_FromLong(0);
    int  gpuId = 0;
    int  cpuNum = 0;
    int  noSetDefaultPath = 0;
    char* kwarg_names[] = { (char*)"gpuId",(char*)"cpuNum", (char*)"noDefaultPath", NULL };
    int sts;

    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "i|ii", kwarg_names, &gpuId, &cpuNum, &noSetDefaultPath))
        return PyLong_FromLong(-1);
    
    if (!noSetDefaultPath && sr_get_path_size() <= 0)
    {
        PyObject* pyModule = PyImport_ImportModule("sr_vulkan");
        PyObject* v = PyObject_GetAttrString(pyModule, "__file__");

        PyObject* pathModule = PyImport_ImportModule("os.path");
        PyObject* func = PyObject_GetAttrString(pathModule, "dirname");

        PyObject* pyargs = PyTuple_New(1);
        PyTuple_SET_ITEM(pyargs, 0, v);
        PyObject* rel = PyObject_CallObject(func, pyargs);


#if _WIN32
        const wchar_t* path = NULL;
        PyObject* pyPathObj = NULL;
        Py_ssize_t pathLength = 0;
        // 使用 "O" 格式获取通用对象，再通过 PyUnicode_AsWideCharString 显式转换
        if (!PyArg_Parse(rel, "O", &pyPathObj))
        {
            Py_RETURN_NONE;
        }
        if (pyPathObj && pyPathObj != Py_None)
        {
            path = PyUnicode_AsWideCharString(pyPathObj, &pathLength);
            if (!path)
            {
                PyErr_SetString(PyExc_TypeError, "Failed to convert path to wide string");
                Py_RETURN_NONE;
            }
        }
#else 
        const char* path = NULL;
        PyArg_Parse(rel, "s", &path);
#endif
        sts = sr_init_default_path(path);
    }
    sts = sr_init_set(gpuId, cpuNum);
    if (!sts) IsInitSet = true;
    return PyLong_FromLong(sts);
}

static PyObject*
sr_py_set_webp_quality(PyObject* self, PyObject* args)
{
    int quality=0;
    if (!PyArg_ParseTuple(args, "i", &quality))
        return PyLong_FromLong(-1);
    if (quality <= 0 || quality > 100)
    {
        return PyLong_FromLong(-1);
    }
    sr_set_webp_quality(quality);
    return PyLong_FromLong(0);
}

static PyObject*
sr_py_set_auto_transform(PyObject* self, PyObject* args)
{
    int flag = 0;
    if (!PyArg_ParseTuple(args, "p", &flag))
        return PyLong_FromLong(-1);
    sr_set_auto_transform(flag);
    return PyLong_FromLong(0);
}


static PyObject*
sr_py_set_realcugan_syncgap(PyObject* self, PyObject* args)
{
    int syncgap = 0;
    if (!PyArg_ParseTuple(args, "i", &syncgap))
        return PyLong_FromLong(-1);
    if (syncgap <= 0 || syncgap > 3)
    {
        return PyLong_FromLong(-1);
    }
    sr_set_realcugan_syncgap(syncgap);
    return PyLong_FromLong(0);
}

static PyObject*
sr_py_clear(PyObject* self, PyObject* args)
{
    if (!IsInitSet)
    {
        return PyLong_FromLong(0);
    }
    sr_clear();
    return PyLong_FromLong(0);
}


static PyObject*
sr_py_get_error(PyObject* self, PyObject* args)
{
    std::string err = sr_get_error();
    return PyUnicode_FromString(err.c_str());
}

static PyObject*
sr_py_set_debug(PyObject* self, PyObject* args)
{
    unsigned int isDebug;
    if (!PyArg_ParseTuple(args, "i", &isDebug))
        Py_RETURN_NONE;
    sr_set_debug(bool(isDebug));
    return PyLong_FromLong(0);
}

static PyObject*
sr_py_get_model_name(PyObject* self, PyObject* args)
{
    int modelIndex = 0;
    if (!PyArg_ParseTuple(args, "i", &modelIndex))
        Py_RETURN_NONE;
    std::string name = sr_get_model_name(modelIndex);
    if (name.empty()) {
        char errMsg[512];
        sprintf(errMsg, "[SR_VULKAN] index error, index:%d", modelIndex);
        sr_set_error(errMsg);
        Py_RETURN_NONE;
    }
    return PyUnicode_FromString(name.c_str());
}

static PyObject*
sr_py_get_model_list(PyObject* self, PyObject* args)
{
    (void)self;
    (void)args;
    std::vector<SrModelInfo> models = sr_get_model_list();
    PyObject* pyList = PyList_New(static_cast<Py_ssize_t>(models.size()));
    if (!pyList)
        return NULL;
    for (size_t i = 0; i < models.size(); ++i)
    {
        const SrModelInfo& m = models[i];
        PyObject* dict = Py_BuildValue(
            "{s:i,s:i,s:s,s:s,s:s,s:s,s:i,s:i,s:i,s:O}",
            "index", m.index,
            "ttaIndex", m.index + 1,
            "name", m.name.c_str(),
            "modelDir", m.modelDir.c_str(),
            "fileName", m.fileName.c_str(),
            "engine", sr_engine_to_string(m.engine),
            "scale", m.scale,
            "noise", m.noise,
            "prepadding", m.prepadding,
            "isBuiltin", m.isBuiltin ? Py_True : Py_False
        );
        if (!dict)
        {
            Py_DECREF(pyList);
            return NULL;
        }
        PyList_SET_ITEM(pyList, static_cast<Py_ssize_t>(i), dict);
    }
    return pyList;
}

static PyObject*
sr_py_register_model(PyObject* self, PyObject* args, PyObject* kwargs)
{
    const char* modelName = NULL;
    const char* modelDir = NULL;
    int scale = 4;
    int prepadding = -1;
    const char* engineStr = "realesrgan";
    int noise = -1;
    const char* fileName = NULL;
    char* kwarg_names[] = {
        (char*)"modelName",
        (char*)"modelDir",
        (char*)"scale",
        (char*)"prepadding",
        (char*)"engine",
        (char*)"noise",
        (char*)"fileName",
        NULL
    };
    if (!PyArg_ParseTupleAndKeywords(
            args, kwargs, "ssi|iziz", kwarg_names,
            &modelName, &modelDir, &scale, &prepadding, &engineStr, &noise, &fileName))
    {
        PyErr_Clear();
        sr_set_error("invalid params");
        return PyLong_FromLong(-1);
    }
    SrEngine engine = SrEngine::RealESRGAN;
    if (!sr_parse_engine(engineStr, engine))
    {
        sr_set_error("invalid engine, must be waifu2x, realcugan, realsr, or realesrgan");
        return PyLong_FromLong(-1);
    }
    int modelIndex = sr_register_model(modelName, modelDir, scale, prepadding, engine, noise, fileName, false);
    return PyLong_FromLong(modelIndex);
}

static PyObject*
sr_py_set_path(PyObject* self, PyObject* args)
{
    int sts;
#if _WIN32
    const wchar_t* modelPath = 0;
    PyObject* pyModelPathObj = NULL; // 声明 PyObject 指针接收参数
    if (!PyArg_ParseTuple(args, "|O", &pyModelPathObj)) // 使用 "O" 格式获取通用对象
    {
        Py_RETURN_NONE;
    }
    if (pyModelPathObj && pyModelPathObj != Py_None) 
    {
        modelPath = PyUnicode_AsWideCharString(pyModelPathObj, NULL);  // 转换为 wchar_t*
        if (!modelPath) 
        {
            Py_RETURN_NONE;
        }
    }
#else
    const char* modelPath = 0;
    if (!PyArg_ParseTuple(args, "|s", &modelPath))
        Py_RETURN_NONE;
#endif

    if (modelPath)
    {
        sts = sr_init_path(modelPath);
    }
    else
    {
        PyObject* pyModule = PyImport_ImportModule("sr_vulkan");
        PyObject* v = PyObject_GetAttrString(pyModule, "__file__");

        PyObject* pathModule = PyImport_ImportModule("os.path");
        PyObject* func = PyObject_GetAttrString(pathModule, "dirname");

        PyObject* pyargs = PyTuple_New(1);
        PyTuple_SET_ITEM(pyargs, 0, v);
        PyObject* rel = PyObject_CallObject(func, pyargs);
#if _WIN32
        const wchar_t* path = NULL;
        PyObject* pyPathObj = NULL;
        Py_ssize_t pathLength = 0;
        // 使用 "O" 格式获取通用对象，再通过 PyUnicode_AsWideCharString 显式转换
        if (!PyArg_Parse(rel, "O", &pyPathObj)) 
        {
            Py_RETURN_NONE;
        }
        if (pyPathObj && pyPathObj != Py_None) 
        {
            path = PyUnicode_AsWideCharString(pyPathObj, &pathLength);
            if (!path) 
            {
                PyErr_SetString(PyExc_TypeError, "Failed to convert path to wide string");
                Py_RETURN_NONE;
            }
        }
#else
        const char* path = NULL;
        PyArg_Parse(rel, "s", &path);
#endif
        sts = sr_init_path(path);
    }
    return PyLong_FromLong(sts);
}

static PyObject*
sr_py_remove_wait(PyObject* self, PyObject* args, PyObject* kwargs)
{
    if (!IsInitSet)
    {
        Py_RETURN_NONE;
    }
    PyObject* bufobj;
    char * kwarg_names[] = { (char*)"backIds", NULL };
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "O", kwarg_names, &bufobj))
        Py_RETURN_NONE;

    Py_ssize_t list_len = PyObject_Size(bufobj);
    if (list_len <= 0)
    {
        Py_RETURN_NONE;
    }
    std::set<int> taskIds;
    PyObject* list_item = NULL;
    Py_ssize_t  taskId=0;
    for (int i = 0; i < list_len; i++)
    {
        list_item = PyList_GetItem(bufobj, i);
        PyArg_Parse(list_item, "n", &taskId);
        taskIds.insert(taskId);
    }
    sr_remove_wait(taskIds);
    return PyLong_FromLong(0);
}

static PyObject*
sr_py_remove(PyObject* self, PyObject* args, PyObject* kwargs)
{
    if (!IsInitSet)
    {
        Py_RETURN_NONE;
    }
    PyObject* bufobj;

    char* kwarg_names[] = { (char*)"backIds", NULL };
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "O", kwarg_names, &bufobj))
        Py_RETURN_NONE;

    Py_ssize_t list_len = PyObject_Size(bufobj);
    if (list_len <= 0)
    {
        Py_RETURN_NONE;
    }
    std::set<int> taskIds;
    PyObject* list_item = NULL;
    Py_ssize_t  taskId;
    for (int i = 0; i < list_len; i++)
    {
        list_item = PyList_GetItem(bufobj, i);
        PyArg_Parse(list_item, "n", &taskId);
        taskIds.insert(taskId);
    }
    sr_remove(taskIds);
    return PyLong_FromLong(0);
}


static PyObject*
sr_py_add(PyObject* self, PyObject* args, PyObject* kwargs)
{
    if (!IsInitSet)
    {
        sr_set_error("sr_vulkan not init");
        return PyLong_FromLong(-1);
    }
    const char* b = NULL;
    Py_ssize_t size;
    int sts = 1;
    int callBack = 0;
    int modelIndex = 0;
    const char* format = NULL;
    int width = 0;
    int high = 0;
    int tileSize = 0;
    float scale = 0;

    char* kwarg_names[] = { (char*)"data",(char*)"modelIndex",(char*)"backId",(char*)"scale", (char*)"format", (char *)"tileSize", NULL };
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "y#iif|si", kwarg_names, &b, &size, &modelIndex, &callBack, &scale, &format, &tileSize))
    {
        PyErr_Clear();
        char* kwarg_names2[] = { (char*)"data",(char*)"modelIndex",(char*)"backId", (char*)"width", (char*)"height",(char*)"format", (char*)"tileSize", NULL};
        if (!PyArg_ParseTupleAndKeywords(args, kwargs, "y#iiii|si", kwarg_names2, &b, &size, &modelIndex, &callBack, &width, &high, &format, &tileSize))
        {
            sr_set_error("invalid params");
            return PyLong_FromLong(-2);
        }
    }
        
    //fprintf(stdout, "point:%p, size:%d, index:%d, back:%d, scale:%f \n", b, size, modelIndex, callBack, scale);
    if (!b)
    {
        sr_set_error("invalid data");
        return PyLong_FromLong(-3);
    }
    //b = (unsigned char* )PyBytes_AsString((PyObject*)c);
    unsigned char* data = NULL;

    PyThreadState* save;
    save = PyEval_SaveThread();
    data = (unsigned char*)malloc(size);
    memcpy(data, b, size);
    sts = sr_addData(data, size, callBack, modelIndex, format, width, high, scale, tileSize);
    PyEval_RestoreThread(save);

    return PyLong_FromLong(sts);
}

static PyObject*
sr_py_convert(PyObject* self, PyObject* args, PyObject* kwargs)
{
    const char* b = NULL;
    Py_ssize_t size;
    int sts = 1;
    const char* format = NULL;
    int width = 0;
    int height = 0;
    void* out = NULL;
    unsigned long outSize = 0;

    char* kwarg_names[] = { (char*)"data",(char*)"format", (char *)"width", (char *)"height", NULL };
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "y#s|ii", kwarg_names, &b, &size, &format, &width, &height))
    {
        sr_set_error("invalid params");
        Py_RETURN_NONE;
    }
        
    //fprintf(stdout, "point:%p, size:%d, index:%d, back:%d, scale:%f \n", b, size, modelIndex, callBack, scale);
    if (!b)
    {
        sr_set_error("invalid data");
        Py_RETURN_NONE;
    }
    //b = (unsigned char* )PyBytes_AsString((PyObject*)c);
    unsigned char* data = NULL;

    PyThreadState* save;
    save = PyEval_SaveThread();
    data = (unsigned char*)malloc(size);
    memcpy(data, b, size);
    sts = sr_convert(data, size, format, width, height, out, outSize);
    PyEval_RestoreThread(save);
    if (sts <= 0)
    {
        Py_RETURN_NONE;
    }
    PyObject* py_bytes = PyBytes_FromStringAndSize(reinterpret_cast<const char*>(out), static_cast<Py_ssize_t>(outSize));
    if (out) free(out);
    return py_bytes;
}

static PyObject*
sr_py_get_info(PyObject* self, PyObject* args)
{
    if (!IsInit)
    {
        Py_RETURN_NONE;
    }
    int gpu_count = ncnn::get_gpu_count();
    PyObject* pyList = PyList_New(gpu_count);
    if (gpu_count <= 0)
    {
        return pyList;
    }
    for (int i = 0; i < gpu_count; i++)
    {
        const char* name = ncnn::get_gpu_info(i).device_name();
        PyObject* item = Py_BuildValue("s", name);
        PyList_SetItem(pyList, i, item);
    }
    return pyList;
}


static PyObject*
sr_py_get_gpu_core(PyObject* self, PyObject* args, PyObject* kwargs)
{
    if (!IsInit)
    {
        return PyLong_FromLong(0);
    }
    int gpuId = 0;
    char* kwarg_names[] = { (char*)"gpuId", NULL };
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "|i", kwarg_names, &gpuId))
        Py_RETURN_NONE;

    int gpu_count = ncnn::get_gpu_count();
    if (gpu_count <= 0)
    {
        return PyLong_FromLong(0);
    }
    if (gpuId < 0 || gpuId >= gpu_count) {
        return PyLong_FromLong(0);
    }

    int gpu_queue_count = ncnn::get_gpu_info(gpuId).compute_queue_count();
    return PyLong_FromLong(gpu_queue_count);
}

static PyObject*
sr_py_get_cpu_core(PyObject* self, PyObject* args)
{
    if (!IsInit)
    {
        return PyLong_FromLong(0);
    }
    int cpu_queue_count = ncnn::get_cpu_count();
    return PyLong_FromLong(cpu_queue_count);
}


static PyObject*
sr_py_load(PyObject* self, PyObject* args, PyObject* kwargs)
{
    if (!IsInitSet) 
    { 
        sr_set_error("sr_vulkan not init");
        Py_RETURN_NONE; 
    }
    void* out = NULL;
    unsigned long outSize = 0;
    int block = 0;
    double tick = 0;
    int callBack;
    char* kwarg_names[] = { (char*)"block", NULL };
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "|i", kwarg_names, &block))
        Py_RETURN_NONE;
    PyThreadState* save;
    save = PyEval_SaveThread();
    char format[16] = "";

    int sts = sr_getData(out, outSize, tick, callBack, format, block);
    PyEval_RestoreThread(save);
    if (sts <= 0)
    {
        Py_RETURN_NONE;
    }
    PyObject* data = Py_BuildValue("y#sid", (char*)out, (Py_ssize_t)outSize, format, callBack, tick);
    if (out) free(out);
    return data;
}

static PyObject*
sr_py_load2(PyObject* self, PyObject* args, PyObject* kwargs)
{
    if (!IsInitSet)
    {
        sr_set_error("sr_vulkan not init");
        Py_RETURN_NONE;
    }
    int block = 0;
    char* kwarg_names[] = { (char*)"block", NULL };
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "|i", kwarg_names, &block))
        Py_RETURN_NONE;

    SrTaskResult result;
    PyThreadState* save;
    save = PyEval_SaveThread();
    int sts = sr_getData2(result, block);
    PyEval_RestoreThread(save);
    if (sts <= 0)
    {
        Py_RETURN_NONE;
    }

    PyObject* dict = Py_BuildValue(
        "{s:y#,s:s,s:s,s:i,s:i,s:i,s:i,s:i,s:O,s:i,s:d,s:d,s:d,s:d,s:s}",
        "data", (char*)result.out, (Py_ssize_t)result.outSize,
        "format", result.format.c_str(),
        "inFormat", result.inFormat.c_str(),
        "inWidth", result.inWidth,
        "inHeight", result.inHeight,
        "outWidth", result.outWidth,
        "outHeight", result.outHeight,
        "modelIndex", result.modelIndex,
        "isAnimated", result.isAnimated ? Py_True : Py_False,
        "backId", result.callBack,
        "tick", result.tick,
        "decodeTick", result.decodeTick,
        "procTick", result.procTick,
        "encodeTick", result.encodeTick,
        "error", result.err.c_str()
    );
    if (result.out) free(result.out);
    return dict;
}

static PyObject*
sr_py_stop(PyObject* self, PyObject* args, PyObject* kwargs)
{
    if (!IsInit)
    {
        return PyLong_FromLong(0);
    }
    //Py_ssize_t block = 0;
    //char* kwarg_names[] = { (char*)"block", NULL };
    //if (!PyArg_ParseTupleAndKeywords(args, kwargs, "|i", kwarg_names, &block))
    //    Py_RETURN_NONE;
    IsInit = false;
    IsInitSet = false;
    PyThreadState* save;
    save = PyEval_SaveThread();
    int sts = sr_stop();
    PyEval_RestoreThread(save);
    return PyLong_FromLong(sts);
}


static PyObject*
sr_py_version(PyObject* self, PyObject* args)
{
    PyObject* data = Py_BuildValue("s", Version);
    return data;
}
