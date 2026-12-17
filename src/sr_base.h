#ifndef SR_BASE_H
#define SR_BASE_H

#include <string>

// ncnn
#include "net.h"
#include "gpu.h"
#include "layer.h"

class SuperResolution
{
public:
    virtual ~SuperResolution() = default;
    virtual int process(const ncnn::Mat& inimage, ncnn::Mat& outimage, int tileSize = 0, bool tta_mode = false) const { return -1; };

public:
    int noise;
    int scale;
    int tilesize;
    int prepadding;
    std::string mode_name;
};

#endif // SR_BASE_H
