#pragma once
#include "../Environments/instrset_detect.h"
#include <stddef.h>
#include <stdint.h>

// Row functions of StripeMaskPass and ContinuousMask. All instruction sets give the same result as plain C++.
struct FrcKernels
{
	const char* name;

	// sums[i] += src[i]
	void (*addRow)(uint16_t* sums, const uint8_t* src, int n);
	// sums[y] = sum of the first blk pixels of row y; blk is at most 257
	void (*sumRows)(uint16_t* sums, const uint8_t* src, ptrdiff_t pitch, int rows, int blk);
	// dst[i] = sums[i] / count
	void (*average)(uint8_t* dst, const uint16_t* sums, int n, int count);
	// flags[i] = 1 if the largest and smallest of src[i] .. src[i + window - 1] differ by at least thr, else 0
	void (*contrast)(uint8_t* flags, const uint8_t* src, int n, int window, int thr);

	// sums[i] += add[i] - sub[i]
	void (*slide8)(uint32_t* sums, const uint8_t* add, const uint8_t* sub, int n);
	void (*slide16)(uint32_t* sums, const uint16_t* add, const uint16_t* sub, int n);
	// dst[i] = src[i] > thr ? (rowEnd[i] - rowStart[i] + column[i]) / count : 0; the sum must be below 2^24 except for plain C++
	void (*mean8)(uint8_t* dst, const uint8_t* src, const uint32_t* rowEnd, const uint32_t* rowStart, const uint32_t* column, int n, int count, int thr);
	void (*mean16)(uint16_t* dst, const uint16_t* src, const uint32_t* rowEnd, const uint32_t* rowStart, const uint32_t* column, int n, int count, int thr);
	// dst[i] = src[i] > thr ? average of the pixels left .. right of the row and top .. bottom of the column : 0, added in this order
	void (*meanFloat)(float* dst, const float* src, ptrdiff_t pitch, int n, int left, int right, int top, int bottom, int thr);
};

const FrcKernels& frcKernelsC();
#ifdef FRC_X86
const FrcKernels& frcKernelsSse2();
const FrcKernels& frcKernelsAvx2();
#endif
#ifdef FRC_NEON
const FrcKernels& frcKernelsNeon();
#endif

// The best set of the CPU.
const FrcKernels& frcKernels();
