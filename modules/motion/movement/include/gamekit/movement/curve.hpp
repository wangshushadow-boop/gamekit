#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace gamekit::movement {
enum class Curve {none,linear,smooth,sampled};

// 样本按等时间间隔排列，端点不外推。
inline double curve_progress(Curve curve,double elapsed,double duration,
                             std::span<const double> samples={}) noexcept {
    if(!(duration>0)||!std::isfinite(duration)||!std::isfinite(elapsed))return 0;
    const double t=std::clamp(elapsed/duration,0.,1.);
    switch(curve){
    case Curve::none:return 0;
    case Curve::linear:return t;
    case Curve::smooth:return t*t*(3-2*t);
    case Curve::sampled:
        if(samples.empty())return 0;
        const double x=t*(samples.size()-1);
        const auto i=static_cast<std::size_t>(x);
        return i+1==samples.size()?samples.back():std::lerp(samples[i],samples[i+1],x-i);
    }
    return 0;
}
}
