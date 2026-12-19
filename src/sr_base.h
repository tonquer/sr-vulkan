#ifndef SR_BASE_H
#define SR_BASE_H

#include <cstdint>
#include <string>

// ncnn
#include "net.h"
#include "gpu.h"
#include "layer.h"

enum class SrEngine
{
    Waifu2x = 0,
    RealCUGAN = 1,
    RealSR = 2,
    RealESRGAN = 3,
};

#if _WIN32
typedef std::wstring SrPath;
#else
typedef std::string SrPath;
#endif

class SuperResolution
{
public:
    virtual ~SuperResolution() = default;
    virtual int load(const SrPath& parampath, const SrPath& modelpath) = 0;
    virtual int process(const ncnn::Mat& inimage, ncnn::Mat& outimage, int tileSize = 0, bool tta_mode = false) const { return -1; }
    virtual bool supports_cpu() const { return true; }
    virtual int default_prepadding() const { return 10; }
    virtual int default_tilesize(int gpuid, uint32_t heap_budget) const { (void)gpuid; (void)heap_budget; return 200; }

public:
    int noise = -1;
    int scale = 2;
    int tilesize = 0;
    int prepadding = 0;
    std::string mode_name;
};

#endif // SR_BASE_H
