#############################################################################
##
## MIT License
##
## Copyright (c) 2021 tonquer
##
## Permission is hereby granted, free of charge, to any person obtaining a copy
## of this software and associated documentation files (the "Software"), to deal
## in the Software without restriction, including without limitation the rights
## to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
## copies of the Software, and to permit persons to whom the Software is
## furnished to do so, subject to the following conditions:
##
## The above copyright notice and this permission notice shall be included in all
## copies or substantial portions of the Software.
##
## THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
## IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
## FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
## AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
## LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
## OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
## SOFTWARE.
##
#############################################################################
"""Type stubs and API documentation for the ``sr_vulkan.sr_vulkan`` native module."""

import sys
from typing import List, Optional, Tuple, Union, overload

if sys.version_info >= (3, 8):
    from typing import Literal, TypedDict
else:
    from typing_extensions import Literal, TypedDict

# ---------------------------------------------------------------------------
# Built-in model index constants (standard mode: odd indices, starting from 1)
# ---------------------------------------------------------------------------

# Waifu2x CUnet
MODEL_WAIFU2X_CUNET_UP1X_DENOISE0X: int = ...
MODEL_WAIFU2X_CUNET_UP1X_DENOISE1X: int = ...
MODEL_WAIFU2X_CUNET_UP1X_DENOISE2X: int = ...
MODEL_WAIFU2X_CUNET_UP1X_DENOISE3X: int = ...
MODEL_WAIFU2X_CUNET_UP2X: int = ...
MODEL_WAIFU2X_CUNET_UP2X_DENOISE0X: int = ...
MODEL_WAIFU2X_CUNET_UP2X_DENOISE1X: int = ...
MODEL_WAIFU2X_CUNET_UP2X_DENOISE2X: int = ...
MODEL_WAIFU2X_CUNET_UP2X_DENOISE3X: int = ...

# Waifu2x UpConv-7 Anime
MODEL_WAIFU2X_ANIME_UP2X: int = ...
MODEL_WAIFU2X_ANIME_UP2X_DENOISE0X: int = ...
MODEL_WAIFU2X_ANIME_UP2X_DENOISE1X: int = ...
MODEL_WAIFU2X_ANIME_UP2X_DENOISE2X: int = ...
MODEL_WAIFU2X_ANIME_UP2X_DENOISE3X: int = ...

# Waifu2x UpConv-7 Photo
MODEL_WAIFU2X_PHOTO_UP2X: int = ...
MODEL_WAIFU2X_PHOTO_UP2X_DENOISE0X: int = ...
MODEL_WAIFU2X_PHOTO_UP2X_DENOISE1X: int = ...
MODEL_WAIFU2X_PHOTO_UP2X_DENOISE2X: int = ...
MODEL_WAIFU2X_PHOTO_UP2X_DENOISE3X: int = ...

# Real-CUGAN Pro
MODEL_REALCUGAN_PRO_UP2X: int = ...
MODEL_REALCUGAN_PRO_UP2X_CONSERVATIVE: int = ...
MODEL_REALCUGAN_PRO_UP2X_DENOISE3X: int = ...
MODEL_REALCUGAN_PRO_UP3X: int = ...
MODEL_REALCUGAN_PRO_UP3X_CONSERVATIVE: int = ...
MODEL_REALCUGAN_PRO_UP3X_DENOISE3X: int = ...

# Real-CUGAN SE
MODEL_REALCUGAN_SE_UP2X: int = ...
MODEL_REALCUGAN_SE_UP2X_CONSERVATIVE: int = ...
MODEL_REALCUGAN_SE_UP2X_DENOISE1X: int = ...
MODEL_REALCUGAN_SE_UP2X_DENOISE2X: int = ...
MODEL_REALCUGAN_SE_UP2X_DENOISE3X: int = ...
MODEL_REALCUGAN_SE_UP3X: int = ...
MODEL_REALCUGAN_SE_UP3X_CONSERVATIVE: int = ...
MODEL_REALCUGAN_SE_UP3X_DENOISE3X: int = ...
MODEL_REALCUGAN_SE_UP4X: int = ...
MODEL_REALCUGAN_SE_UP4X_CONSERVATIVE: int = ...
MODEL_REALCUGAN_SE_UP4X_DENOISE3X: int = ...

# Real-CUGAN NOSE
MODEL_REALCUGAN_NOSE_UP2X_DENOISE: int = ...

# RealSR
MODEL_REALSR_DF2K_UP4X: int = ...

# Real-ESRGAN
MODEL_REALESRGAN_ANIMAVIDEOV3_UP2X: int = ...
MODEL_REALESRGAN_ANIMAVIDEOV3_UP3X: int = ...
MODEL_REALESRGAN_ANIMAVIDEOV3_UP4X: int = ...
MODEL_REALESRGAN_X4PLUS_UP4X: int = ...
MODEL_REALESRGAN_X4PLUSANIME_UP4X: int = ...

# APISR
MODEL_APISR_RRDB_UP2X: int = ...
MODEL_APISR_RRDB_UP4X: int = ...

# ClearReality
MODEL_CLEAR_REALITY_V1_SOFT_UP4X: int = ...
MODEL_CLEAR_REALITY_V1_UP4X: int = ...

# Ani4K
MODEL_ANI4KV2_G6I2_COMPACT_UP2X: int = ...
MODEL_ANI4KV2_G6I2_ULTRACOMPACT_UP2X: int = ...

# Nomos
MODEL_NOMOS8K_SPAN_OTF_WEAK_UP4X: int = ...
MODEL_NOMOS8K_SPAN_OTF_MEDIUM_UP4X: int = ...
MODEL_NOMOS8K_SPAN_OTF_STRONG_UP4X: int = ...
MODEL_NOMOS8K_SC_UP4X: int = ...
MODEL_NOMOS_WEBPHOTO_ESRGAN_UP4X: int = ...

# JaNai
MODEL_ANIMEJANAI_HD_V3_COMPACT_UP2X: int = ...
MODEL_ANIMEJANAI_HD_V3_ULTRACOMPACT_UP2X: int = ...
MODEL_ANIMEJANAI_HD_V3_SUPERULTRACOMPACT_UP2X: int = ...
MODEL_ANIMEJANAI_HD_V3SHARP1_COMPACT_UP2X: int = ...
MODEL_ANIMEJANAI_HD_V3SHARP1_ULTRACOMPACT_UP2X: int = ...
MODEL_ANIMEJANAI_HD_V3SHARP1_SUPERULTRACOMPACT_UP2X: int = ...
MODEL_ANIMEJANAI_SD_V1BETA34_COMPACT_UP2X: int = ...
MODEL_ILLUSTRATIONJANAI_V1_ESRGAN_UP2X: int = ...
MODEL_ILLUSTRATIONJANAI_V1_ESRGAN_UP4X: int = ...
MODEL_ILLUSTRATIONJANAI_V3DENOISE_SPAN_S_UP2X: int = ...
MODEL_ILLUSTRATIONJANAI_V3DETAIL_SPAN_S_UP2X: int = ...
MODEL_MANGAJANAI_1200P_V1_ESRGAN_UP2X: int = ...
MODEL_MANGAJANAI_1300P_V1_ESRGAN_UP2X: int = ...
MODEL_MANGAJANAI_1400P_V1_ESRGAN_UP2X: int = ...
MODEL_MANGAJANAI_1500P_V1_ESRGAN_UP2X: int = ...
MODEL_MANGAJANAI_1600P_V1_ESRGAN_UP2X: int = ...
MODEL_MANGAJANAI_1920P_V1_ESRGAN_UP2X: int = ...
MODEL_MANGAJANAI_2048P_V1_ESRGAN_UP2X: int = ...
MODEL_MANGAJANAI_1200P_V1_ESRGAN_UP4X: int = ...
MODEL_MANGAJANAI_1300P_V1_ESRGAN_UP4X: int = ...
MODEL_MANGAJANAI_1400P_V1_ESRGAN_UP4X: int = ...
MODEL_MANGAJANAI_1500P_V1_ESRGAN_UP4X: int = ...
MODEL_MANGAJANAI_1600P_V1_ESRGAN_UP4X: int = ...
MODEL_MANGAJANAI_1920P_V1_ESRGAN_UP4X: int = ...
MODEL_MANGAJANAI_2048P_V1_ESRGAN_UP4X: int = ...

# OpenModelDB
MODEL_MODERN_SPANIMATION_V2_UP2X: int = ...
MODEL_ANIMESHARP_UP4X: int = ...
MODEL_MANGA109_ATTEMPT_UP4X: int = ...
MODEL_ULTRASHARP_UP4X: int = ...
MODEL_REMACRI_UP4X: int = ...
MODEL_NMKD_SIAX_UP4X: int = ...
MODEL_NMKD_SUPERSCALE_SP_UP4X: int = ...

# Auto routers
MODEL_MANGAJANAI_AUTO_UP2X: int = ...
MODEL_MANGAJANAI_AUTO_UP4X: int = ...
MODEL_JANAI_AUTO_ESRGAN_UP2X: int = ...
MODEL_JANAI_AUTO_ESRGAN_UP4X: int = ...

# ---------------------------------------------------------------------------
# Built-in model index constants (TTA mode: even indices, higher quality / slower)
# ---------------------------------------------------------------------------

# Waifu2x CUnet (TTA)
MODEL_WAIFU2X_CUNET_UP1X_DENOISE0X_TTA: int = ...
MODEL_WAIFU2X_CUNET_UP1X_DENOISE1X_TTA: int = ...
MODEL_WAIFU2X_CUNET_UP1X_DENOISE2X_TTA: int = ...
MODEL_WAIFU2X_CUNET_UP1X_DENOISE3X_TTA: int = ...
MODEL_WAIFU2X_CUNET_UP2X_TTA: int = ...
MODEL_WAIFU2X_CUNET_UP2X_DENOISE0X_TTA: int = ...
MODEL_WAIFU2X_CUNET_UP2X_DENOISE1X_TTA: int = ...
MODEL_WAIFU2X_CUNET_UP2X_DENOISE2X_TTA: int = ...
MODEL_WAIFU2X_CUNET_UP2X_DENOISE3X_TTA: int = ...

# Waifu2x UpConv-7 Anime (TTA)
MODEL_WAIFU2X_ANIME_UP2X_TTA: int = ...
MODEL_WAIFU2X_ANIME_UP2X_DENOISE0X_TTA: int = ...
MODEL_WAIFU2X_ANIME_UP2X_DENOISE1X_TTA: int = ...
MODEL_WAIFU2X_ANIME_UP2X_DENOISE2X_TTA: int = ...
MODEL_WAIFU2X_ANIME_UP2X_DENOISE3X_TTA: int = ...

# Waifu2x UpConv-7 Photo (TTA)
MODEL_WAIFU2X_PHOTO_UP2X_TTA: int = ...
MODEL_WAIFU2X_PHOTO_UP2X_DENOISE0X_TTA: int = ...
MODEL_WAIFU2X_PHOTO_UP2X_DENOISE1X_TTA: int = ...
MODEL_WAIFU2X_PHOTO_UP2X_DENOISE2X_TTA: int = ...
MODEL_WAIFU2X_PHOTO_UP2X_DENOISE3X_TTA: int = ...

# Real-CUGAN Pro (TTA)
MODEL_REALCUGAN_PRO_UP2X_TTA: int = ...
MODEL_REALCUGAN_PRO_UP2X_CONSERVATIVE_TTA: int = ...
MODEL_REALCUGAN_PRO_UP2X_DENOISE3X_TTA: int = ...
MODEL_REALCUGAN_PRO_UP3X_TTA: int = ...
MODEL_REALCUGAN_PRO_UP3X_CONSERVATIVE_TTA: int = ...
MODEL_REALCUGAN_PRO_UP3X_DENOISE3X_TTA: int = ...

# Real-CUGAN SE (TTA)
MODEL_REALCUGAN_SE_UP2X_TTA: int = ...
MODEL_REALCUGAN_SE_UP2X_CONSERVATIVE_TTA: int = ...
MODEL_REALCUGAN_SE_UP2X_DENOISE1X_TTA: int = ...
MODEL_REALCUGAN_SE_UP2X_DENOISE2X_TTA: int = ...
MODEL_REALCUGAN_SE_UP2X_DENOISE3X_TTA: int = ...
MODEL_REALCUGAN_SE_UP3X_TTA: int = ...
MODEL_REALCUGAN_SE_UP3X_CONSERVATIVE_TTA: int = ...
MODEL_REALCUGAN_SE_UP3X_DENOISE3X_TTA: int = ...
MODEL_REALCUGAN_SE_UP4X_TTA: int = ...
MODEL_REALCUGAN_SE_UP4X_CONSERVATIVE_TTA: int = ...
MODEL_REALCUGAN_SE_UP4X_DENOISE3X_TTA: int = ...

# Real-CUGAN NOSE (TTA)
MODEL_REALCUGAN_NOSE_UP2X_DENOISE_TTA: int = ...

# RealSR (TTA)
MODEL_REALSR_DF2K_UP4X_TTA: int = ...

# Real-ESRGAN (TTA)
MODEL_REALESRGAN_ANIMAVIDEOV3_UP2X_TTA: int = ...
MODEL_REALESRGAN_ANIMAVIDEOV3_UP3X_TTA: int = ...
MODEL_REALESRGAN_ANIMAVIDEOV3_UP4X_TTA: int = ...
MODEL_REALESRGAN_X4PLUS_UP4X_TTA: int = ...
MODEL_REALESRGAN_X4PLUSANIME_UP4X_TTA: int = ...

# APISR (TTA)
MODEL_APISR_RRDB_UP2X_TTA: int = ...
MODEL_APISR_RRDB_UP4X_TTA: int = ...

# ClearReality (TTA)
MODEL_CLEAR_REALITY_V1_SOFT_UP4X_TTA: int = ...
MODEL_CLEAR_REALITY_V1_UP4X_TTA: int = ...

# Ani4K (TTA)
MODEL_ANI4KV2_G6I2_COMPACT_UP2X_TTA: int = ...
MODEL_ANI4KV2_G6I2_ULTRACOMPACT_UP2X_TTA: int = ...

# Nomos (TTA)
MODEL_NOMOS8K_SPAN_OTF_WEAK_UP4X_TTA: int = ...
MODEL_NOMOS8K_SPAN_OTF_MEDIUM_UP4X_TTA: int = ...
MODEL_NOMOS8K_SPAN_OTF_STRONG_UP4X_TTA: int = ...
MODEL_NOMOS8K_SC_UP4X_TTA: int = ...
MODEL_NOMOS_WEBPHOTO_ESRGAN_UP4X_TTA: int = ...

# JaNai (TTA)
MODEL_ANIMEJANAI_HD_V3_COMPACT_UP2X_TTA: int = ...
MODEL_ANIMEJANAI_HD_V3_ULTRACOMPACT_UP2X_TTA: int = ...
MODEL_ANIMEJANAI_HD_V3_SUPERULTRACOMPACT_UP2X_TTA: int = ...
MODEL_ANIMEJANAI_HD_V3SHARP1_COMPACT_UP2X_TTA: int = ...
MODEL_ANIMEJANAI_HD_V3SHARP1_ULTRACOMPACT_UP2X_TTA: int = ...
MODEL_ANIMEJANAI_HD_V3SHARP1_SUPERULTRACOMPACT_UP2X_TTA: int = ...
MODEL_ANIMEJANAI_SD_V1BETA34_COMPACT_UP2X_TTA: int = ...
MODEL_ILLUSTRATIONJANAI_V1_ESRGAN_UP2X_TTA: int = ...
MODEL_ILLUSTRATIONJANAI_V1_ESRGAN_UP4X_TTA: int = ...
MODEL_ILLUSTRATIONJANAI_V3DENOISE_SPAN_S_UP2X_TTA: int = ...
MODEL_ILLUSTRATIONJANAI_V3DETAIL_SPAN_S_UP2X_TTA: int = ...
MODEL_MANGAJANAI_1200P_V1_ESRGAN_UP2X_TTA: int = ...
MODEL_MANGAJANAI_1300P_V1_ESRGAN_UP2X_TTA: int = ...
MODEL_MANGAJANAI_1400P_V1_ESRGAN_UP2X_TTA: int = ...
MODEL_MANGAJANAI_1500P_V1_ESRGAN_UP2X_TTA: int = ...
MODEL_MANGAJANAI_1600P_V1_ESRGAN_UP2X_TTA: int = ...
MODEL_MANGAJANAI_1920P_V1_ESRGAN_UP2X_TTA: int = ...
MODEL_MANGAJANAI_2048P_V1_ESRGAN_UP2X_TTA: int = ...
MODEL_MANGAJANAI_1200P_V1_ESRGAN_UP4X_TTA: int = ...
MODEL_MANGAJANAI_1300P_V1_ESRGAN_UP4X_TTA: int = ...
MODEL_MANGAJANAI_1400P_V1_ESRGAN_UP4X_TTA: int = ...
MODEL_MANGAJANAI_1500P_V1_ESRGAN_UP4X_TTA: int = ...
MODEL_MANGAJANAI_1600P_V1_ESRGAN_UP4X_TTA: int = ...
MODEL_MANGAJANAI_1920P_V1_ESRGAN_UP4X_TTA: int = ...
MODEL_MANGAJANAI_2048P_V1_ESRGAN_UP4X_TTA: int = ...

# OpenModelDB (TTA)
MODEL_MODERN_SPANIMATION_V2_UP2X_TTA: int = ...
MODEL_ANIMESHARP_UP4X_TTA: int = ...
MODEL_MANGA109_ATTEMPT_UP4X_TTA: int = ...
MODEL_ULTRASHARP_UP4X_TTA: int = ...
MODEL_REMACRI_UP4X_TTA: int = ...
MODEL_NMKD_SIAX_UP4X_TTA: int = ...
MODEL_NMKD_SUPERSCALE_SP_UP4X_TTA: int = ...

# Auto routers (TTA)
MODEL_MANGAJANAI_AUTO_UP2X_TTA: int = ...
MODEL_MANGAJANAI_AUTO_UP4X_TTA: int = ...
MODEL_JANAI_AUTO_ESRGAN_UP2X_TTA: int = ...
MODEL_JANAI_AUTO_ESRGAN_UP4X_TTA: int = ...

# Type aliases
_FORMAT = Literal["", "jpg", "jpeg", "png", "bmp", "webp", "apng", "jxl"]
_ENGINE = Literal["realesrgan", "waifu2x", "realcugan", "realsr"]
_LOAD_RESULT = Tuple[Optional[bytes], str, int, float]

class ModelInfo(TypedDict):
    """Model metadata dictionary returned by ``getModelList()``."""
    index: int
    ttaIndex: int
    name: str
    modelDir: str
    fileName: str
    engine: _ENGINE
    scale: int
    noise: int
    prepadding: int
    isBuiltin: bool

class LoadResult(TypedDict):
    """Result dictionary returned by ``load2()``."""
    data: Optional[bytes]
    format: str
    inFormat: str
    inWidth: int
    inHeight: int
    outWidth: int
    outHeight: int
    modelIndex: int
    isAnimated: bool
    backId: int
    tick: float
    decodeTick: float
    procTick: float
    encodeTick: float
    error: str


# ---------------------------------------------------------------------------
# Initialization & device queries
# ---------------------------------------------------------------------------

def init() -> int:
    """Initialize ncnn and the Vulkan GPU instance.

    Must be called before ``getGpuInfo()``, ``getGpuCoreNum()``, ``getCpuCoreNum()``,
    ``setThreadNum()``, and ``initSet()``.

    Returns:
        0 on success (or if already initialized), or < 0 on Vulkan/GPU init failure
        (CPU mode can still be used via ``initSet(gpuId=-1)``).
    """

def getGpuInfo() -> Optional[List[str]]:
    """Get the list of available Vulkan GPU device names.

    Returns:
        List of GPU device name strings (empty list if no Vulkan GPU is available),
        or None if ``init()`` has not been called.
    """

def getGpuCoreNum(gpuId: int = 0) -> int:
    """Get the Vulkan compute queue count for a GPU.

    Args:
        gpuId: GPU index from ``getGpuInfo()`` (default 0).

    Returns:
        Compute queue count, or 0 if not initialized or ``gpuId`` is out of range.
    """

def getCpuCoreNum() -> int:
    """Get the number of CPU cores reported by ncnn.

    Returns:
        CPU core count, or 0 if ``init()`` has not been called.
    """

def setThreadNum(decodeNum: int, procNum: int, encodeNum: int) -> int:
    """Set worker thread counts for decode, proc, and encode stages.

    Must be called after ``init()`` and before ``initSet()``.

    Args:
        decodeNum: Number of image decode threads (0..128; 0 uses default 1).
        procNum: Number of super-resolution inference threads (0..128; 0 uses default 1).
        encodeNum: Number of image encode threads (0..128; 0 uses default 1).

    Returns:
        0 on success; -1 if not initialized, ``initSet()`` already called, or values
        out of range; -2 on invalid arguments.
    """

def initSet(gpuId: int, cpuNum: int = 0, noDefaultPath: int = 0) -> int:
    """Configure the compute device and start worker threads.

    Must be called after ``init()``.

    Args:
        gpuId: GPU index from ``getGpuInfo()``, or -1 for CPU mode
            (automatically falls back to -1 if no Vulkan GPU is available).
        cpuNum: CPU thread count in CPU mode (0..128; 0 uses ``max(1, cpu_count // 2)``).
        noDefaultPath: If 0 (default) and ``setModelPath()`` was not called, uses the
            ``sr_vulkan`` package directory as the default model search path (for
            pip-installed ``sr-vulkan-model-*`` packages). Set non-zero to skip.

    Returns:
        0 on success (or if already initialized), or -1 on error (check ``getLastError()``).
    """

def stop() -> int:
    """Clear all queues, stop worker threads, release ncnn/Vulkan resources, and reset state.

    Returns:
        0.
    """


# ---------------------------------------------------------------------------
# Configuration & models
# ---------------------------------------------------------------------------

def setDebug(isDebug: Union[bool, int]) -> int:
    """Enable or disable debug logging to stdout/stderr (positional argument only).

    Args:
        isDebug: True/1 to enable debug logs, False/0 to disable (default False).

    Returns:
        0 on success.
    """

def setWebpQuality(quality: int) -> int:
    """Set WebP output encoding quality (positional argument only).

    Args:
        quality: Quality from 1 (smaller output, lower quality) to 100 (best quality,
            default 100).

    Returns:
        0 on success, or -1 if ``quality`` is outside 1..100.
    """

def setAutoTransform(flag: bool) -> int:
    """Enable or disable automatic EXIF orientation transform on decode (positional argument only).

    Args:
        flag: True to auto-orient images according to EXIF metadata (default True),
            False to disable.

    Returns:
        0 on success, or -1 on invalid argument.
    """

def setRealcuganSyncgap(syncgap: int) -> int:
    """Set Real-CUGAN tile syncgap mode (positional argument only).

    Args:
        syncgap: 1 (slow, highest quality, default), 2 (medium), or 3 (fast).

    Returns:
        0 on success, or -1 if ``syncgap`` is outside 1..3.
    """

def setModelPath(path: Optional[str] = None) -> int:
    """Set the custom root directory for model files (positional argument only).

    Args:
        path: Directory containing model subdirectories (``waifu2x``, ``realcugan``,
            ``realesrgan``, ``realsr``, or custom ``modelDir``). If omitted or None,
            uses the ``sr_vulkan`` package directory.

    Returns:
        0 on success.
    """

def getModelName(modelIndex: int) -> Optional[str]:
    """Get the model name for a built-in or registered custom model index (positional argument only).

    Args:
        modelIndex: Model index (accepts both normal and TTA indices).

    Returns:
        Model name string on success (with ``_TTA`` suffix for TTA indices),
        or None if ``modelIndex`` is invalid (check ``getLastError()``).
    """

def getModelList() -> List[ModelInfo]:
    """Return metadata dicts for all registered models (built-in and custom).

    Returns:
        List of ``ModelInfo`` dicts with keys ``index``, ``ttaIndex``, ``name``,
        ``modelDir``, ``fileName``, ``engine``, ``scale``, ``noise``,
        ``prepadding``, and ``isBuiltin``.
    """

def registerModel(
    modelName: str,
    modelDir: str,
    scale: int,
    prepadding: int = -1,
    engine: Optional[_ENGINE] = "realesrgan",
    noise: int = -1,
    fileName: Optional[str] = "",
) -> int:
    """Register a super-resolution ncnn model (``<fileName>.param`` and ``<fileName>.bin``).

    Re-registering the same ``(modelName, modelDir)`` updates metadata if changed
    and returns the existing ``modelIndex``.

    Args:
        modelName: Logical model name for registration and ``getModelName()``.
        modelDir: Directory containing the model files (absolute path, subdirectory
            relative to the path set by ``setModelPath()``/default path, or ``""`` for
            the base model directory).
        scale: Native upscale ratio (1, 2, 3, or 4).
        prepadding: Border prepadding in pixels (-1 = engine default, >= 0 = explicit).
        engine: SuperResolution engine (``"realesrgan"``, ``"waifu2x"``,
            ``"realcugan"``, or ``"realsr"``; default ``"realesrgan"``, case-insensitive).
        noise: Optional denoise level (default -1; used by ``waifu2x``/``realcugan``).
        fileName: Model filename without ``.param``/``.bin`` extension (default ``""``
            or None uses ``modelName``).

    Returns:
        Registered ``modelIndex`` (odd int >= 1; TTA mode index is ``modelIndex + 1``),
        or -1 on error (check ``getLastError()``).
    """


# ---------------------------------------------------------------------------
# Task submission, conversion & queue management
# ---------------------------------------------------------------------------

@overload
def add(
    data: bytes,
    modelIndex: int,
    backId: int,
    scale: float,
    format: _FORMAT = "",
    tileSize: int = 0,
) -> int:
    """Enqueue an asynchronous super-resolution task scaled by a target ratio.

    Args:
        data: Input image bytes (supports jpg/jpeg, png, bmp, gif, webp, animated webp,
            apng, jxl).
        modelIndex: Built-in ``MODEL_*`` constant, custom index from ``registerModel()``
            (``modelIndex + 1`` for TTA), or < 0 to skip SR inference and only resize/convert.
        backId: User-defined integer callback ID returned with the result in ``load()``.
        scale: Target upscale factor (> 0).
        format: Export format (``""`` keeps input format; ``gif`` defaults to ``webp``).
            Supported: ``""``, ``"jpg"``, ``"jpeg"``, ``"png"``, ``"bmp"``, ``"webp"``,
            ``"apng"``, ``"jxl"``.
        tileSize: Tile size in pixels (0 = auto-select by model and GPU heap budget;
            lower values reduce VRAM/RAM usage).

    Returns:
        Positive task ID (> 0) on success; -1 if not initialized or invalid scale/format;
        -2 on invalid parameters; -3 on invalid data.
    """

@overload
def add(
    data: bytes,
    modelIndex: int,
    backId: int,
    width: int,
    height: int,
    format: _FORMAT = "",
    tileSize: int = 0,
) -> int:
    """Enqueue an asynchronous super-resolution task resized to exact output dimensions.

    Args:
        data: Input image bytes (supports jpg/jpeg, png, bmp, gif, webp, animated webp,
            apng, jxl).
        modelIndex: Built-in ``MODEL_*`` constant, custom index from ``registerModel()``
            (``modelIndex + 1`` for TTA), or < 0 to skip SR inference and only resize/convert.
        backId: User-defined integer callback ID returned with the result in ``load()``.
        width: Target output width in pixels (> 0).
        height: Target output height in pixels (> 0).
        format: Export format (``""`` keeps input format; ``gif`` defaults to ``webp``).
            Supported: ``""``, ``"jpg"``, ``"jpeg"``, ``"png"``, ``"bmp"``, ``"webp"``,
            ``"apng"``, ``"jxl"``.
        tileSize: Tile size in pixels (0 = auto-select by model and GPU heap budget;
            lower values reduce VRAM/RAM usage).

    Returns:
        Positive task ID (> 0) on success; -1 if not initialized or invalid scale/format;
        -2 on invalid parameters; -3 on invalid data.
    """

def load(block: int = 0) -> Optional[_LOAD_RESULT]:
    """Retrieve a completed task from the output queue.

    Args:
        block: 0 to block until a result is available or ``stop()`` is called (default 0);
            non-zero (e.g. 1) for non-blocking mode.

    Returns:
        Tuple ``(data, format, backId, tick)`` where ``data`` is output image bytes
        (None if the task failed — check ``getLastError()``), ``format`` is the
        output format string, ``backId`` is the callback ID passed to ``add()``, and
        ``tick`` is total processing time in seconds; or None if not initialized, stopped,
        or no result is ready in non-blocking mode.
    """

def load2(block: int = 0) -> Optional[LoadResult]:
    """Retrieve a completed task from the output queue as an extensible dict.

    Behaves like ``load()``, returning a dictionary instead of a tuple so additional
    fields can be added without breaking callers.

    Args:
        block: 0 to block until a result is available or ``stop()`` is called (default 0);
            non-zero (e.g. 1) for non-blocking mode.

    Returns:
        Dictionary containing:
            - ``"data"`` (``bytes | None``): Output image bytes, or None on task error.
            - ``"format"`` (``str``): Output format string (empty string on task error).
            - ``"inFormat"`` (``str``): Detected input format string (empty string if decode failed).
            - ``"inWidth"`` (``int``): Input image width in pixels (0 if decode failed).
            - ``"inHeight"`` (``int``): Input image height in pixels (0 if decode failed).
            - ``"outWidth"`` (``int``): Output image width in pixels (0 on task error).
            - ``"outHeight"`` (``int``): Output image height in pixels (0 on task error).
            - ``"modelIndex"`` (``int``): Model index passed to ``add()``.
            - ``"isAnimated"`` (``bool``): True if input image has multiple frames (animated), else False.
            - ``"backId"`` (``int``): Callback ID passed to ``add()``.
            - ``"tick"`` (``float``): Total processing time in seconds.
            - ``"decodeTick"`` (``float``): Decode stage time in seconds.
            - ``"procTick"`` (``float``): Inference stage time in seconds.
            - ``"encodeTick"`` (``float``): Encode stage time in seconds.
            - ``"error"`` (``str``): Per-task error message (empty string on success).

        Returns None if not initialized, stopped, or no result is ready in non-blocking mode.
    """

def convert(
    data: bytes,
    format: _FORMAT,
    width: int = 0,
    height: int = 0,
) -> Optional[bytes]:
    """Synchronously convert image format and/or resize an image.

    Does not require ``init()`` or ``initSet()`` to be called first.

    Args:
        data: Input image bytes (supports jpg/jpeg, png, bmp, gif, webp, animated webp,
            apng, jxl).
        format: Export format (``""`` keeps input format; ``gif`` defaults to ``webp``).
            Supported: ``""``, ``"jpg"``, ``"jpeg"``, ``"png"``, ``"bmp"``, ``"webp"``,
            ``"apng"``, ``"jxl"``.
        width: Target output width in pixels (resizing occurs only when both
            ``width > 0`` and ``height > 0``).
        height: Target output height in pixels (resizing occurs only when both
            ``width > 0`` and ``height > 0``).

    Returns:
        Converted image bytes on success, or None on failure (check ``getLastError()``).
    """

def remove(backIds: List[int]) -> Optional[int]:
    """Remove tasks matching ``backIds`` from all queues (decode, proc, encode, and output).

    Args:
        backIds: List of integer callback IDs to remove.

    Returns:
        0 on success, or None if not initialized, invalid argument, or ``backIds`` is empty.
    """

def removeWaitProc(backIds: List[int]) -> Optional[int]:
    """Remove pending tasks matching ``backIds`` from decode and proc queues only.

    Tasks already in the encode or output queues are not removed.

    Args:
        backIds: List of integer callback IDs to remove.

    Returns:
        0 on success, or None if not initialized, invalid argument, or ``backIds`` is empty.
    """

def clear() -> int:
    """Clear all pending and completed tasks from all queues.

    Returns:
        0.
    """


# ---------------------------------------------------------------------------
# Diagnostics & metadata
# ---------------------------------------------------------------------------

def getLastError() -> str:
    """Get the last error message recorded by ``sr_vulkan``.

    Returns:
        Error message string (empty string if no error has occurred).
    """

def getVersion() -> str:
    """Get the ``sr_vulkan`` library version string.

    Project: https://github.com/tonquer/sr-vulkan

    Returns:
        Version string (e.g. ``"2.2.1"``).
    """

# eof
