#pragma once
#include "kernels.h"

// Included by one file per instruction set. Everything is in an unnamed namespace and nothing comes from the standard
// library: a shared inline function could otherwise end up in the program in its AVX2 version.
namespace
{

// Plain C++, also used for the ends of the rows.
namespace plain
{
	void addRow(uint16_t* sums, const uint8_t* src, int n)
	{
		for (int i = 0; i < n; i++)
			sums[i] = uint16_t(sums[i] + src[i]);
	}

	void sumRows(uint16_t* sums, const uint8_t* src, ptrdiff_t pitch, int rows, int blk)
	{
		for (int y = 0; y < rows; y++, src += pitch)
		{
			unsigned sum = 0;
			for (int i = 0; i < blk; i++)
				sum += src[i];
			sums[y] = uint16_t(sum);
		}
	}

	void average(uint8_t* dst, const uint16_t* sums, int n, int count)
	{
		for (int i = 0; i < n; i++)
			dst[i] = uint8_t(sums[i] / count);
	}

	void contrast(uint8_t* flags, const uint8_t* src, int n, int window, int thr)
	{
		for (int i = 0; i < n; i++)
		{
			int low = src[i], high = src[i];
			for (int k = 1; k < window; k++)
			{
				low = src[i + k] < low ? src[i + k] : low;
				high = src[i + k] > high ? src[i + k] : high;
			}
			flags[i] = high - low >= thr;
		}
	}

	template<typename P>
	void slide(uint32_t* sums, const P* add, const P* sub, int n)
	{
		for (int i = 0; i < n; i++)
			sums[i] += uint32_t(add[i]) - uint32_t(sub[i]);
	}

	template<typename P>
	void mean(P* dst, const P* src, const uint32_t* rowEnd, const uint32_t* rowStart, const uint32_t* column, int n, int count, int thr)
	{
		for (int i = 0; i < n; i++)
			dst[i] = src[i] > thr ? P((rowEnd[i] - rowStart[i] + column[i]) / uint32_t(count)) : P(0);
	}

	void meanFloat(float* dst, const float* src, ptrdiff_t pitch, int n, int left, int right, int top, int bottom, int thr)
	{
		const float count = float(right - left + 1 + bottom - top + 1);
		for (int i = 0; i < n; i++)
		{
			float sum = 0;
			if (src[i] > float(thr))
			{
				for (int k = left; k <= right; k++)
					sum += src[i + k];
				for (int k = top; k <= bottom; k++)
					sum += src[i + k * pitch];
				sum /= count;
			}
			dst[i] = sum;
		}
	}
}

// V: operations of an instruction set. Vectors of V::bytes pixels for 8 bit, V::lanes sums of 32 bit.
template<typename V>
struct Kernels
{
	static void addRow(uint16_t* sums, const uint8_t* src, int n)
	{
		int i = 0;
		for (; i + 16 <= n; i += 16)
			V::add16(sums + i, src + i);
		plain::addRow(sums + i, src + i, n - i);
	}

	static void sumRows(uint16_t* sums, const uint8_t* src, ptrdiff_t pitch, int rows, int blk)
	{
		for (int y = 0; y < rows; y++, src += pitch)
		{
			unsigned sum = 0;
			int i = 0;
			for (; i + 16 <= blk; i += 16)
				sum += V::sum16(src + i);
			if (i + 8 <= blk)
			{
				sum += V::sum8(src + i);
				i += 8;
			}
			for (; i < blk; i++)
				sum += src[i];
			sums[y] = uint16_t(sum);
		}
	}

	// A quotient of integers below 2^24 is never rounded up to the next integer in float.
	static void average(uint8_t* dst, const uint16_t* sums, int n, int count)
	{
		const auto divisor = V::setFloat(float(count));
		int i = 0;
		for (; i + V::lanes <= n; i += V::lanes)
			V::store(dst + i, V::divide(V::load(sums + i), divisor));
		plain::average(dst + i, sums + i, n - i, count);
	}

	static void contrast(uint8_t* flags, const uint8_t* src, int n, int window, int thr)
	{
		const auto limit = V::setBytes(uint8_t(thr));
		int i = 0;
		for (; i + V::bytes <= n; i += V::bytes)
		{
			auto low = V::loadBytes(src + i), high = low;
			for (int k = 1; k < window; k++)
			{
				const auto next = V::loadBytes(src + i + k);
				low = V::minBytes(low, next);
				high = V::maxBytes(high, next);
			}
			V::storeFlags(flags + i, V::subBytes(high, low), limit);
		}
		plain::contrast(flags + i, src + i, n - i, window, thr);
	}

	template<typename P>
	static void slide(uint32_t* sums, const P* add, const P* sub, int n)
	{
		int i = 0;
		for (; i + V::lanes <= n; i += V::lanes)
			V::store(sums + i, V::sub(V::add(V::load(sums + i), V::load(add + i)), V::load(sub + i)));
		plain::slide(sums + i, add + i, sub + i, n - i);
	}

	template<typename P>
	static void mean(P* dst, const P* src, const uint32_t* rowEnd, const uint32_t* rowStart, const uint32_t* column, int n, int count, int thr)
	{
		const auto divisor = V::setFloat(float(count));
		const auto limit = V::set(uint32_t(thr));
		int i = 0;
		for (; i + V::lanes <= n; i += V::lanes)
		{
			const auto sum = V::add(V::sub(V::load(rowEnd + i), V::load(rowStart + i)), V::load(column + i));
			V::store(dst + i, V::zeroUnlessAbove(V::divide(sum, divisor), V::load(src + i), limit));
		}
		plain::mean(dst + i, src + i, rowEnd + i, rowStart + i, column + i, n - i, count, thr);
	}

	static void meanFloat(float* dst, const float* src, ptrdiff_t pitch, int n, int left, int right, int top, int bottom, int thr)
	{
		const auto divisor = V::setFloat(float(right - left + 1 + bottom - top + 1));
		const auto limit = V::setFloat(float(thr));
		int i = 0;
		for (; i + V::lanes <= n; i += V::lanes)
		{
			auto sum = V::setFloat(0.0f);
			const auto above = V::aboveFloat(V::loadFloat(src + i), limit);
			if (V::any(above))
			{
				for (int k = left; k <= right; k++)
					sum = V::addFloat(sum, V::loadFloat(src + i + k));
				for (int k = top; k <= bottom; k++)
					sum = V::addFloat(sum, V::loadFloat(src + i + k * pitch));
				sum = V::keep(V::divideFloat(sum, divisor), above);
			}
			V::storeFloat(dst + i, sum);
		}
		plain::meanFloat(dst + i, src + i, pitch, n - i, left, right, top, bottom, thr);
	}

	static const FrcKernels& table(const char* name)
	{
		static const FrcKernels kernels = { name, addRow, sumRows, average, contrast, slide<uint8_t>, slide<uint16_t>,
			mean<uint8_t>, mean<uint16_t>, meanFloat };
		return kernels;
	}
};

}
