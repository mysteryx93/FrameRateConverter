#include "ContinuousMaskBase.h"
#include <algorithm>
#include <limits>
#include <vector>

const char* ContinuousMaskBase::PluginName = "ContinuousMask";

ContinuousMaskBase::ContinuousMaskBase(ICommonVideo* _child, const ICommonEnvironment& env, int _radius, int _thr) :
	source(_child), radius(_radius), thr(_thr), bitsPerSample(_child->BitsPerSample()), kernels(frcKernels())
{
	if (radius <= 1)
	{
		env.ThrowError("radius must be above 1");
	}
	else if (thr < 0 || thr > 255)
	{
		env.ThrowError("thr must be between 0 and 255.");
	}
}

void ContinuousMaskBase::ProcessFrame(const ICommonFrame& src, const ICommonFrame& dst)
{
	for (int i = 0; i < source->NumPlanes(); i++)
	{
		auto width = src.GetWidth(i);
		auto height = src.GetHeight(i);
		auto srcp = src.GetReadPtr(i);
		auto srcPitch = src.GetStride(i);
		auto dstp = dst.GetWritePtr(i);
		auto dstPitch = dst.GetStride(i);

		if (bitsPerSample == 8)
		{
			CalculateInt<uint8_t>(width, height, srcp, srcPitch, dstp, dstPitch);
		}
		else if (bitsPerSample < 32)
		{
			CalculateInt<uint16_t>(width, height, (const uint16_t*)srcp, srcPitch / 2, (uint16_t*)dstp, dstPitch / 2);
		}
		else
		{
			CalculateFloat(width, height, (const float*)srcp, srcPitch / 4, (float*)dstp, dstPitch / 4);
		}
	}
}

static void slide(const FrcKernels& k, uint32_t* sums, const uint8_t* add, const uint8_t* sub, int n)
{
	k.slide8(sums, add, sub, n);
}

static void slide(const FrcKernels& k, uint32_t* sums, const uint16_t* add, const uint16_t* sub, int n)
{
	k.slide16(sums, add, sub, n);
}

static void mean(const FrcKernels& k, uint8_t* dst, const uint8_t* src, const uint32_t* rowEnd, const uint32_t* rowStart, const uint32_t* column, int n, int count, int thr)
{
	k.mean8(dst, src, rowEnd, rowStart, column, n, count, thr);
}

static void mean(const FrcKernels& k, uint16_t* dst, const uint16_t* src, const uint32_t* rowEnd, const uint32_t* rowStart, const uint32_t* column, int n, int count, int thr)
{
	k.mean16(dst, src, rowEnd, rowStart, column, n, count, thr);
}

// Calculate the average of [radius] pixels in all 4 directions, for source pixels having a value.
// The sums of the columns move down with the rows, those of the row are differences of its running sum.
template<typename P> void ContinuousMaskBase::CalculateInt(int width, int height, const P* src, ptrdiff_t srcPitch, P* dst, ptrdiff_t dstPitch)
{
	const int reach = std::min(radius, std::max(width, height)) - 1;
	const std::vector<P> empty(width);
	std::vector<uint32_t> column(width);
	std::vector<uint32_t> running(size_t(width) + 1);

	for (int y = 0; y < std::min(reach, height); y++)
	{
		slide(kernels, column.data(), src + y * srcPitch, empty.data(), width);
	}

	// From inner to innerEnd the row has all pixels.
	const int inner = std::min(reach, width);
	const int innerEnd = std::max(inner, width - reach);

	for (int y = 0; y < height; y++)
	{
		const P* row = src + y * srcPitch;
		P* out = dst + y * dstPitch;
		const P* added = y + reach < height ? row + reach * srcPitch : empty.data();
		const P* removed = y - reach - 1 >= 0 ? row - (reach + 1) * srcPitch : empty.data();
		slide(kernels, column.data(), added, removed, width);
		const int rows = std::min(y + reach, height - 1) - std::max(y - reach, 0) + 1;

		uint32_t sum = 0;
		for (int x = 0; x < width; x++)
		{
			sum += row[x];
			running[x + 1] = sum;
		}

		auto edge = [&](int x)
		{
			const int left = std::max(x - reach, 0);
			const int right = std::min(x + reach, width - 1);
			out[x] = row[x] > thr ? P((running[right + 1] - running[left] + column[x]) / uint32_t(right - left + 1 + rows)) : P(0);
		};
		for (int x = 0; x < inner; x++)
		{
			edge(x);
		}
		if (innerEnd > inner)
		{
			const int count = 2 * reach + 1 + rows;
			const bool exact = uint64_t(count) * std::numeric_limits<P>::max() < (1 << 24);
			mean(exact ? kernels : frcKernelsC(), out + inner, row + inner, running.data() + inner + reach + 1,
				running.data() + inner - reach, column.data() + inner, innerEnd - inner, count, thr);
		}
		for (int x = innerEnd; x < width; x++)
		{
			edge(x);
		}
	}
}

// Adds in a fixed order, moving sums would change the rounding.
void ContinuousMaskBase::CalculateFloat(int width, int height, const float* src, ptrdiff_t srcPitch, float* dst, ptrdiff_t dstPitch)
{
	const int reach = std::min(radius, std::max(width, height)) - 1;
	const int inner = std::min(reach, width);
	const int innerEnd = std::max(inner, width - reach);

	for (int y = 0; y < height; y++)
	{
		const float* row = src + y * srcPitch;
		float* out = dst + y * dstPitch;
		const int top = std::max(-reach, -y);
		const int bottom = std::min(reach, height - 1 - y);
		auto edge = [&](int x)
		{
			frcKernelsC().meanFloat(out + x, row + x, srcPitch, 1, std::max(-reach, -x), std::min(reach, width - 1 - x), top, bottom, thr);
		};
		for (int x = 0; x < inner; x++)
		{
			edge(x);
		}
		kernels.meanFloat(out + inner, row + inner, srcPitch, innerEnd - inner, -reach, reach, top, bottom, thr);
		for (int x = innerEnd; x < width; x++)
		{
			edge(x);
		}
	}
}
