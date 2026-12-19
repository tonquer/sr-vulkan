#ifndef SR_PY_H
#define SR_PY_H

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include "sr_main.h"

static PyObject*
sr_py_init(PyObject* self, PyObject* args);

static PyObject*
sr_py_set_debug(PyObject* self, PyObject* args);

static PyObject*
sr_py_get_model_name(PyObject* self, PyObject* args);

static PyObject*
sr_py_get_model_list(PyObject* self, PyObject* args);

static PyObject*
sr_py_register_model(PyObject* self, PyObject* args, PyObject* kwargs);

static PyObject*
sr_py_set_thread_num(PyObject* self, PyObject* args, PyObject* kwargs);

static PyObject*
sr_py_init_set(PyObject* self, PyObject* args, PyObject* kwargs);

static PyObject*
sr_py_set_webp_quality(PyObject* self, PyObject* args);

static PyObject*
sr_py_set_auto_transform(PyObject* self, PyObject* args);

static PyObject*
sr_py_set_realcugan_syncgap(PyObject* self, PyObject* args);

static PyObject*
sr_py_clear (PyObject* self, PyObject* args);

static PyObject*
sr_py_get_error(PyObject* self, PyObject* args);

static PyObject*
sr_py_remove_wait(PyObject* self, PyObject* args, PyObject* kwargs);

static PyObject*
sr_py_remove(PyObject* self, PyObject* args, PyObject* kwargs);

static PyObject*
sr_py_add(PyObject* self, PyObject* args, PyObject* kwargs);

static PyObject*
sr_py_convert(PyObject* self, PyObject* args, PyObject* kwargs);

static PyObject*
sr_py_load(PyObject* self, PyObject* args, PyObject* kwargs);

static PyObject*
sr_py_load2(PyObject* self, PyObject* args, PyObject* kwargs);

static PyObject*
sr_py_stop(PyObject* self, PyObject* args, PyObject* kwargs);

static PyObject*
sr_py_get_gpu_core(PyObject* self, PyObject* args, PyObject* kwargs);

static PyObject*
sr_py_get_cpu_core(PyObject* self, PyObject* args);

static PyObject*
sr_py_version(PyObject* self, PyObject* args);

static PyObject*
sr_py_set_path(PyObject* self, PyObject* args);

static PyObject*
sr_py_get_info(PyObject* self, PyObject* args);

PyMODINIT_FUNC
PyInit_sr_vulkan(void);

static PyMethodDef SrMethods[] = {
    {"init", sr_py_init, METH_VARARGS,
     "init() -> int\n\n"
     "Initialize ncnn and the Vulkan GPU instance.\n"
     "Returns:\n"
     "    0 on success (or if already initialized), or < 0 on Vulkan/GPU init failure\n"
     "    (CPU mode can still be used via initSet(gpuId=-1)).\n"},
    {"setThreadNum", (PyCFunction)sr_py_set_thread_num, METH_VARARGS | METH_KEYWORDS,
     "setThreadNum(decodeNum, procNum, encodeNum) -> int\n\n"
     "Set worker thread counts for decode, proc, and encode stages.\n"
     "Must be called after init() and before initSet().\n"
     "Args:\n"
     "    decodeNum: Number of decode threads (0..128; 0 uses default 1).\n"
     "    procNum: Number of inference threads (0..128; 0 uses default 1).\n"
     "    encodeNum: Number of encode threads (0..128; 0 uses default 1).\n"
     "Returns:\n"
     "    0 on success, -1 if not initialized / already initSet / out of range, -2 on invalid args.\n"},
    {"initSet", (PyCFunction)sr_py_init_set, METH_VARARGS | METH_KEYWORDS,
     "initSet(gpuId, cpuNum=0, noDefaultPath=0) -> int\n\n"
     "Configure compute device and start worker threads.\n"
     "Must be called after init().\n"
     "Args:\n"
     "    gpuId: GPU index from getGpuInfo(), or -1 for CPU mode (auto-falls back to -1 if no GPU).\n"
     "    cpuNum: Optional CPU thread count in CPU mode (0..128; 0 uses max(1, cpu_count // 2)).\n"
     "    noDefaultPath: Optional (0 or non-zero). If 0 and setModelPath() was not called,\n"
     "        uses the sr_vulkan package directory as the default model search path.\n"
     "Returns:\n"
     "    0 on success (or if already initialized), -1 on error (check getLastError()).\n"},
    {"setWebpQuality", (PyCFunction)sr_py_set_webp_quality, METH_VARARGS,
     "setWebpQuality(quality) -> int\n\n"
     "Set WebP output encoding quality (positional argument only).\n"
     "Args:\n"
     "    quality: Quality from 1 (smaller output, lower quality) to 100 (best quality, default 100).\n"
     "Returns:\n"
     "    0 on success, -1 if quality is out of range (1..100) or invalid.\n"},
    {"setAutoTransform", (PyCFunction)sr_py_set_auto_transform, METH_VARARGS,
     "setAutoTransform(flag) -> int\n\n"
     "Enable or disable automatic EXIF orientation transform on decode (positional argument only).\n"
     "Args:\n"
     "    flag: True to auto-orient images using EXIF metadata (default True), False to disable.\n"
     "Returns:\n"
     "    0 on success, -1 on invalid argument.\n"},
    {"setRealcuganSyncgap", (PyCFunction)sr_py_set_realcugan_syncgap, METH_VARARGS,
     "setRealcuganSyncgap(syncgap) -> int\n\n"
     "Set Real-CUGAN tile syncgap mode (positional argument only).\n"
     "Args:\n"
     "    syncgap: 1 (slow, highest quality, default), 2 (medium), or 3 (fast).\n"
     "Returns:\n"
     "    0 on success, -1 if syncgap is out of range (1..3) or invalid.\n"},
    {"add", (PyCFunction)sr_py_add, METH_VARARGS | METH_KEYWORDS,
     "add(data, modelIndex, backId, scale, format='', tileSize=0) -> int\n"
     "add(data, modelIndex, backId, width, height, format='', tileSize=0) -> int\n\n"
     "Enqueue an asynchronous super-resolution (or resize/format-conversion) task.\n"
     "Args:\n"
     "    data: Input image bytes (supports jpg/jpeg, png, bmp, gif, webp, animated webp, apng, jxl).\n"
     "    modelIndex: Built-in MODEL_* constant, custom index from registerModel() (index + 1 for TTA),\n"
     "        or < 0 to skip SR inference and only resize/convert.\n"
     "    backId: User-defined integer callback ID returned with the result in load().\n"
     "    scale: Target upscale ratio (> 0; mutually exclusive with width/height).\n"
     "    width, height: Target output dimensions in pixels (> 0; mutually exclusive with scale).\n"
     "    format: Optional export format ('' keeps input format; gif defaults to webp).\n"
     "        Supported: '', 'jpg', 'jpeg', 'png', 'bmp', 'webp', 'apng', 'jxl'.\n"
     "    tileSize: Optional tile size (0 = auto-select by model and GPU memory; lower reduces memory).\n"
     "Returns:\n"
     "    Positive task ID (> 0) on success; -1 if not initialized or invalid scale/format;\n"
     "    -2 on invalid parameters; -3 on invalid data.\n"},
    {"convert", (PyCFunction)sr_py_convert, METH_VARARGS | METH_KEYWORDS,
     "convert(data, format, width=0, height=0) -> bytes | None\n\n"
     "Synchronously convert image format and/or resize an image (does not require init/initSet).\n"
     "Args:\n"
     "    data: Input image bytes (supports jpg/jpeg, png, bmp, gif, webp, animated webp, apng, jxl).\n"
     "    format: Export format ('' keeps input format; gif defaults to webp).\n"
     "        Supported: '', 'jpg', 'jpeg', 'png', 'bmp', 'webp', 'apng', 'jxl'.\n"
     "    width: Optional target width in pixels (resize occurs only when both width > 0 and height > 0).\n"
     "    height: Optional target height in pixels (resize occurs only when both width > 0 and height > 0).\n"
     "Returns:\n"
     "    Converted image bytes on success, or None on failure (check getLastError()).\n"},
    {"getGpuInfo", (PyCFunction)sr_py_get_info, METH_VARARGS,
     "getGpuInfo() -> list[str] | None\n\n"
     "Get the list of available Vulkan GPU device names.\n"
     "Returns:\n"
     "    List of GPU names (empty list if none found), or None if init() has not been called.\n"},
    {"getGpuCoreNum", (PyCFunction)sr_py_get_gpu_core, METH_VARARGS | METH_KEYWORDS,
     "getGpuCoreNum(gpuId=0) -> int\n\n"
     "Get the Vulkan compute queue count for a GPU.\n"
     "Args:\n"
     "    gpuId: GPU index from getGpuInfo() (default 0).\n"
     "Returns:\n"
     "    Compute queue count, or 0 if not initialized or gpuId is out of range.\n"},
    {"getCpuCoreNum", (PyCFunction)sr_py_get_cpu_core, METH_VARARGS,
     "getCpuCoreNum() -> int\n\n"
     "Get the number of CPU cores reported by ncnn.\n"
     "Returns:\n"
     "    CPU core count, or 0 if init() has not been called.\n"},
    {"remove", (PyCFunction)sr_py_remove, METH_VARARGS | METH_KEYWORDS,
     "remove(backIds) -> int | None\n\n"
     "Remove tasks matching backIds from all queues (decode, proc, encode, and output).\n"
     "Args:\n"
     "    backIds: List of integer callback IDs to remove.\n"
     "Returns:\n"
     "    0 on success, or None if not initialized, invalid argument, or backIds is empty.\n"},
    {"clear", (PyCFunction)sr_py_clear, METH_VARARGS,
     "clear() -> int\n\n"
     "Clear all pending and completed tasks from all queues.\n"
     "Returns:\n"
     "    0.\n"},
    {"removeWaitProc", (PyCFunction)sr_py_remove_wait, METH_VARARGS | METH_KEYWORDS,
     "removeWaitProc(backIds) -> int | None\n\n"
     "Remove pending tasks matching backIds from decode and proc queues only.\n"
     "Tasks already in encode or output queues are kept.\n"
     "Args:\n"
     "    backIds: List of integer callback IDs to remove.\n"
     "Returns:\n"
     "    0 on success, or None if not initialized, invalid argument, or backIds is empty.\n"},
    {"load", (PyCFunction)sr_py_load, METH_VARARGS | METH_KEYWORDS,
     "load(block=0) -> tuple[bytes | None, str, int, float] | None\n\n"
     "Retrieve a completed task from the output queue.\n"
     "Args:\n"
     "    block: 0 to block until a result is ready or stop() is called (default 0);\n"
     "        non-zero (e.g. 1) for non-blocking mode.\n"
     "Returns:\n"
     "    (data, format, backId, tick) where data is output image bytes (None on task error,\n"
     "    check getLastError()), format is output format string, backId is the callback ID,\n"
     "    and tick is total processing time in seconds; or None if not initialized, stopped,\n"
     "    or no result is ready in non-blocking mode.\n"},
    {"load2", (PyCFunction)sr_py_load2, METH_VARARGS | METH_KEYWORDS,
     "load2(block=0) -> dict | None\n\n"
     "Retrieve a completed task from the output queue as an extensible dict.\n"
     "Args:\n"
     "    block: 0 to block until a result is ready or stop() is called (default 0);\n"
     "        non-zero (e.g. 1) for non-blocking mode.\n"
     "Returns:\n"
     "    Dict with keys:\n"
     "        'data' (bytes | None): Output image bytes, or None on task error.\n"
     "        'format' (str): Output format string (empty string on task error).\n"
     "        'inFormat' (str): Detected input format string (empty string if decode failed).\n"
     "        'inWidth' (int): Input image width in pixels (0 if decode failed).\n"
     "        'inHeight' (int): Input image height in pixels (0 if decode failed).\n"
     "        'outWidth' (int): Output image width in pixels (0 on task error).\n"
     "        'outHeight' (int): Output image height in pixels (0 on task error).\n"
     "        'modelIndex' (int): Model index passed to add().\n"
     "        'isAnimated' (bool): True if input image has multiple frames (animated), else False.\n"
     "        'backId' (int): Callback ID passed to add().\n"
     "        'tick' (float): Total processing time in seconds.\n"
     "        'decodeTick' (float): Decode stage time in seconds.\n"
     "        'procTick' (float): Inference stage time in seconds.\n"
     "        'encodeTick' (float): Encode stage time in seconds.\n"
     "        'error' (str): Per-task error message (empty string on success).\n"
     "    Or None if not initialized, stopped, or no result is ready in non-blocking mode.\n"},
    {"getLastError", (PyCFunction)sr_py_get_error, METH_VARARGS,
     "getLastError() -> str\n\n"
     "Get the last error message recorded by sr_vulkan.\n"
     "Returns:\n"
     "    Error message string (empty string if no error).\n"},
    {"stop", (PyCFunction)sr_py_stop, METH_VARARGS | METH_KEYWORDS,
     "stop() -> int\n\n"
     "Clear all queues, signal worker threads to exit, release ncnn/Vulkan resources, and reset state.\n"
     "Returns:\n"
     "    0.\n"},
    {"getVersion", sr_py_version, METH_VARARGS,
     "getVersion() -> str\n\n"
     "Get the sr_vulkan library version string.\n"
     "Project: https://github.com/tonquer/sr-vulkan\n"},
    {"setDebug", sr_py_set_debug, METH_VARARGS,
     "setDebug(isDebug) -> int\n\n"
     "Enable or disable debug logging to stdout/stderr (positional argument only).\n"
     "Args:\n"
     "    isDebug: True/1 to enable debug logs, False/0 to disable (default False).\n"
     "Returns:\n"
     "    0 on success.\n"},
    {"setModelPath", sr_py_set_path, METH_VARARGS,
     "setModelPath(path=None) -> int\n\n"
     "Set the custom root directory for model files (positional argument only).\n"
     "Args:\n"
     "    path: Directory path containing model subdirectories (waifu2x, realcugan, realesrgan, realsr,\n"
     "        or custom modelDir). If omitted or None, uses the sr_vulkan package directory.\n"
     "Returns:\n"
     "    0 on success.\n"},
    {"getModelName", sr_py_get_model_name, METH_VARARGS,
     "getModelName(modelIndex) -> str | None\n\n"
     "Get the model name for a built-in or registered custom model index (positional argument only).\n"
     "Args:\n"
     "    modelIndex: Model index (supports both normal and TTA indices).\n"
     "Returns:\n"
     "    Model name string on success (with '_TTA' suffix for TTA indices), or None if modelIndex is invalid (check getLastError()).\n"},
    {"getModelList", sr_py_get_model_list, METH_NOARGS,
     "getModelList() -> list[dict]\n\n"
     "Return metadata dicts for all registered models (built-in and custom).\n"
     "Each dict contains: 'index', 'ttaIndex', 'name', 'modelDir', 'fileName',\n"
     "'engine', 'scale', 'noise', 'prepadding', 'isBuiltin'.\n"},
    {"registerModel", (PyCFunction)sr_py_register_model, METH_VARARGS | METH_KEYWORDS,
     "registerModel(modelName, modelDir, scale, prepadding=-1, engine='realesrgan', noise=-1, fileName='') -> int\n\n"
     "Register a super-resolution ncnn model (<fileName>.param and <fileName>.bin).\n"
     "Re-registering the same (modelName, modelDir) updates metadata and returns the existing index.\n"
     "Args:\n"
     "    modelName: Logical model name for registration and getModelName().\n"
     "    modelDir: Directory containing the model files (absolute path, subdirectory under\n"
     "        model path set by setModelPath()/default path, or '' for the base model directory).\n"
     "    scale: Native upscale ratio (1, 2, 3, or 4).\n"
     "    prepadding: Optional border prepadding in pixels (-1 = engine default, >= 0 = explicit).\n"
     "    engine: Optional SuperResolution engine ('realesrgan', 'waifu2x', 'realcugan', 'realsr';\n"
     "        default 'realesrgan', case-insensitive).\n"
     "    noise: Optional denoise level (default -1; used by waifu2x/realcugan).\n"
     "    fileName: Optional model filename without .param/.bin extension (default '' uses modelName).\n"
     "Returns:\n"
     "    Registered modelIndex (odd int >= 1; TTA index is modelIndex + 1), or -1 on error (check getLastError()).\n"},
    {NULL, NULL, 0, NULL}        /* Sentinel */
};

static int sr_vulkan_exec(PyObject *m) {
    sr_init_builtin_models();
    std::vector<SrModelInfo> models = sr_get_model_list();
    char modelName[256];
    char modelNameTTa[256];
    for (size_t j = 0; j < models.size(); j++)
    {
        const SrModelInfo& info = models[j];
        if (!info.isBuiltin)
            continue;
        snprintf(modelName, sizeof(modelName), "MODEL_%s", info.name.c_str());
        snprintf(modelNameTTa, sizeof(modelNameTTa), "%s_TTA", modelName);
        if (PyModule_AddIntConstant(m, modelName, info.index) < 0) {
            return -1;
        }
        if (PyModule_AddIntConstant(m, modelNameTTa, info.index + 1) < 0) {
            return -1;
        }
    }
    return 0;
}

static struct PyModuleDef_Slot Slots[] = {
    {Py_mod_exec, (void*)sr_vulkan_exec},
#ifdef Py_MOD_GIL_NOT_USED
    // Python 3.13+ freethreading support
    {Py_mod_gil, (void*)Py_MOD_GIL_NOT_USED},
#endif
    {0, NULL}
};

static struct PyModuleDef sr_vulkan_module = {
    PyModuleDef_HEAD_INIT,
    "sr_vulkan",   /* name of module */
    "Super-resolution and image format conversion module powered by ncnn and Vulkan.", /* module documentation, may be NULL */
    0,       /* size of per-interpreter state of the module,
                 or -1 if the module keeps state in global variables. */
    SrMethods,
    Slots,
    NULL, NULL, NULL
};


static bool IsInit = false;
static bool IsInitSet = false;
static const char* Version = "2.2.1";
#endif 