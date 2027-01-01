#pragma once
#include "../Environments/Common.h"
#include "kernels.h"
#include <cstring>
#include <cstdint>

class ContinuousMaskBase
{
public:
	static const char* PluginName;

private:
	// ICommonEnvironment& env;
	const int radius;
	const int thr;
	const int bitsPerSample;
	const FrcKernels& kernels;

protected:
	ContinuousMaskBase(ICommonVideo* _child, const ICommonEnvironment& _env, int _radius, int _thr);
	~ContinuousMaskBase() {}
	void ProcessFrame(const ICommonFrame& src, const ICommonFrame& dst);
	ICommonVideo* source;

	// P: data type of each pixel
	template<typename P> void CalculateInt(int width, int height, const P* src, ptrdiff_t srcPitch, P* dst, ptrdiff_t dstPitch);
	void CalculateFloat(int width, int height, const float* src, ptrdiff_t srcPitch, float* dst, ptrdiff_t dstPitch);
};
