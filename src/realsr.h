// realsr implemented with ncnn library

#ifndef REALSR_H
#define REALSR_H

#include <string>

#include "sr_base.h"
// ncnn
#include "net.h"
#include "gpu.h"
#include "layer.h"

class RealSR : public SuperResolution
{
public:
    RealSR(int gpuid, bool tta_mode = false, int num_threads = 1, const char* name = NULL);
    ~RealSR();

    int load(const SrPath& parampath, const SrPath& modelpath) override;

    int process(const ncnn::Mat& inimage, ncnn::Mat& outimage, int tileSize = 0, bool tta_mode = false) const override;

    int process_cpu(const ncnn::Mat& inimage, ncnn::Mat& outimage, int tileSize = 0, bool tta_mode = false) const;

    int default_prepadding() const override;
    int default_tilesize(int gpuid, uint32_t heap_budget) const override;


private:
    ncnn::VulkanDevice* vkdev;
    ncnn::Net net;
    ncnn::Pipeline* realsr_preproc;
    ncnn::Pipeline* realsr_postproc;
    ncnn::Pipeline* realsr_preproc_tta;
    ncnn::Pipeline* realsr_postproc_tta;
    ncnn::Layer* bicubic_4x;
};

#endif // REALSR_H
