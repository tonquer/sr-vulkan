// realesrgan implemented with ncnn library

#ifndef REALESRGAN_H
#define REALESRGAN_H

#include "sr_base.h"
#include <string>

// ncnn
#include "net.h"
#include "gpu.h"
#include "layer.h"

class RealESRGAN : public SuperResolution
{
public:
    RealESRGAN(int gpuid, bool tta_mode = false, int num_threads = 1, const char* name = NULL);
    ~RealESRGAN();

    int load(const SrPath& parampath, const SrPath& modelpath) override;

    int process(const ncnn::Mat& inimage, ncnn::Mat& outimage, int tileSize = 0, bool tta_mode = false) const override;

    bool supports_cpu() const override { return false; }
    int default_prepadding() const override;
    int default_tilesize(int gpuid, uint32_t heap_budget) const override;

private:
    ncnn::Net net;
    ncnn::Pipeline* realesrgan_preproc;
    ncnn::Pipeline* realesrgan_postproc;
    ncnn::Pipeline* realesrgan_preproc_tta;
    ncnn::Pipeline* realesrgan_postproc_tta;
    ncnn::Layer* bicubic_2x;
    ncnn::Layer* bicubic_3x;
    ncnn::Layer* bicubic_4x;
};

#endif // REALESRGAN_H
