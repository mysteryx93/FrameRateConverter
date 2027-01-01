#include "kernels_impl.hpp"

#ifdef FRC_X86
#include <emmintrin.h>
#include <string.h>

namespace
{
struct Sse2
{
	static const int lanes = 4, bytes = 16;

	static void add16(uint16_t* sums, const uint8_t* src)
	{
		const __m128i zero = _mm_setzero_si128(), s = loadBytes(src);
		__m128i* p = reinterpret_cast<__m128i*>(sums);
		_mm_storeu_si128(p, _mm_add_epi16(_mm_loadu_si128(p), _mm_unpacklo_epi8(s, zero)));
		_mm_storeu_si128(p + 1, _mm_add_epi16(_mm_loadu_si128(p + 1), _mm_unpackhi_epi8(s, zero)));
	}
	static unsigned sum16(const uint8_t* src)
	{
		const __m128i s = _mm_sad_epu8(loadBytes(src), _mm_setzero_si128());
		return unsigned(_mm_cvtsi128_si32(s) + _mm_extract_epi16(s, 4));
	}
	static unsigned sum8(const uint8_t* src)
	{
		return unsigned(_mm_cvtsi128_si32(_mm_sad_epu8(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(src)), _mm_setzero_si128())));
	}

	static __m128i loadBytes(const uint8_t* p) { return _mm_loadu_si128(reinterpret_cast<const __m128i*>(p)); }
	static __m128i setBytes(uint8_t x) { return _mm_set1_epi8(char(x)); }
	static __m128i minBytes(__m128i a, __m128i b) { return _mm_min_epu8(a, b); }
	static __m128i maxBytes(__m128i a, __m128i b) { return _mm_max_epu8(a, b); }
	static __m128i subBytes(__m128i a, __m128i b) { return _mm_sub_epi8(a, b); }
	static void storeFlags(uint8_t* p, __m128i x, __m128i limit)
	{
		_mm_storeu_si128(reinterpret_cast<__m128i*>(p), _mm_and_si128(_mm_cmpeq_epi8(_mm_max_epu8(x, limit), x), _mm_set1_epi8(1)));
	}

	static __m128i load(const uint8_t* p)
	{
		int x;
		memcpy(&x, p, 4);
		const __m128i zero = _mm_setzero_si128();
		return _mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128(x), zero), zero);
	}
	static __m128i load(const uint16_t* p) { return _mm_unpacklo_epi16(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(p)), _mm_setzero_si128()); }
	static __m128i load(const uint32_t* p) { return _mm_loadu_si128(reinterpret_cast<const __m128i*>(p)); }
	static void store(uint8_t* p, __m128i x)
	{
		x = _mm_packs_epi32(x, x);
		const int y = _mm_cvtsi128_si32(_mm_packus_epi16(x, x));
		memcpy(p, &y, 4);
	}
	static void store(uint16_t* p, __m128i x)
	{
		// SSE2 only packs signed values
		x = _mm_sub_epi32(x, _mm_set1_epi32(32768));
		_mm_storel_epi64(reinterpret_cast<__m128i*>(p), _mm_xor_si128(_mm_packs_epi32(x, x), _mm_set1_epi16(-32768)));
	}
	static void store(uint32_t* p, __m128i x) { _mm_storeu_si128(reinterpret_cast<__m128i*>(p), x); }
	static __m128i set(uint32_t x) { return _mm_set1_epi32(int(x)); }
	static __m128i add(__m128i a, __m128i b) { return _mm_add_epi32(a, b); }
	static __m128i sub(__m128i a, __m128i b) { return _mm_sub_epi32(a, b); }
	static __m128i divide(__m128i a, __m128 b) { return _mm_cvttps_epi32(_mm_div_ps(_mm_cvtepi32_ps(a), b)); }
	static __m128i zeroUnlessAbove(__m128i x, __m128i value, __m128i limit) { return _mm_and_si128(x, _mm_cmpgt_epi32(value, limit)); }

	static __m128 setFloat(float x) { return _mm_set1_ps(x); }
	static __m128 loadFloat(const float* p) { return _mm_loadu_ps(p); }
	static void storeFloat(float* p, __m128 x) { _mm_storeu_ps(p, x); }
	static __m128 addFloat(__m128 a, __m128 b) { return _mm_add_ps(a, b); }
	static __m128 divideFloat(__m128 a, __m128 b) { return _mm_div_ps(a, b); }
	static __m128 aboveFloat(__m128 a, __m128 b) { return _mm_cmpgt_ps(a, b); }
	static bool any(__m128 mask) { return _mm_movemask_ps(mask) != 0; }
	static __m128 keep(__m128 x, __m128 mask) { return _mm_and_ps(x, mask); }
};
}

const FrcKernels& frcKernelsSse2() { return Kernels<Sse2>::table("sse2"); }
#endif // FRC_X86

#ifdef FRC_NEON
#include <arm_neon.h>

namespace
{
struct Neon
{
	static const int lanes = 4, bytes = 16;

	static void add16(uint16_t* sums, const uint8_t* src)
	{
		const uint8x16_t s = vld1q_u8(src);
		vst1q_u16(sums, vaddw_u8(vld1q_u16(sums), vget_low_u8(s)));
		vst1q_u16(sums + 8, vaddw_u8(vld1q_u16(sums + 8), vget_high_u8(s)));
	}
	static unsigned sum16(const uint8_t* src) { return vaddlvq_u8(vld1q_u8(src)); }
	static unsigned sum8(const uint8_t* src) { return vaddlv_u8(vld1_u8(src)); }

	static uint8x16_t loadBytes(const uint8_t* p) { return vld1q_u8(p); }
	static uint8x16_t setBytes(uint8_t x) { return vdupq_n_u8(x); }
	static uint8x16_t minBytes(uint8x16_t a, uint8x16_t b) { return vminq_u8(a, b); }
	static uint8x16_t maxBytes(uint8x16_t a, uint8x16_t b) { return vmaxq_u8(a, b); }
	static uint8x16_t subBytes(uint8x16_t a, uint8x16_t b) { return vsubq_u8(a, b); }
	static void storeFlags(uint8_t* p, uint8x16_t x, uint8x16_t limit) { vst1q_u8(p, vandq_u8(vcgeq_u8(x, limit), vdupq_n_u8(1))); }

	static uint32x4_t load(const uint8_t* p)
	{
		const uint8_t four[8] = { p[0], p[1], p[2], p[3] };
		return vmovl_u16(vget_low_u16(vmovl_u8(vld1_u8(four))));
	}
	static uint32x4_t load(const uint16_t* p) { return vmovl_u16(vld1_u16(p)); }
	static uint32x4_t load(const uint32_t* p) { return vld1q_u32(p); }
	static void store(uint8_t* p, uint32x4_t x)
	{
		const uint16x4_t y = vmovn_u32(x);
		const uint8x8_t z = vmovn_u16(vcombine_u16(y, y));
		vst1_lane_u8(p, z, 0);
		vst1_lane_u8(p + 1, z, 1);
		vst1_lane_u8(p + 2, z, 2);
		vst1_lane_u8(p + 3, z, 3);
	}
	static void store(uint16_t* p, uint32x4_t x) { vst1_u16(p, vmovn_u32(x)); }
	static void store(uint32_t* p, uint32x4_t x) { vst1q_u32(p, x); }
	static uint32x4_t set(uint32_t x) { return vdupq_n_u32(x); }
	static uint32x4_t add(uint32x4_t a, uint32x4_t b) { return vaddq_u32(a, b); }
	static uint32x4_t sub(uint32x4_t a, uint32x4_t b) { return vsubq_u32(a, b); }
	static uint32x4_t divide(uint32x4_t a, float32x4_t b) { return vcvtq_u32_f32(vdivq_f32(vcvtq_f32_u32(a), b)); }
	static uint32x4_t zeroUnlessAbove(uint32x4_t x, uint32x4_t value, uint32x4_t limit) { return vandq_u32(x, vcgtq_u32(value, limit)); }

	static float32x4_t setFloat(float x) { return vdupq_n_f32(x); }
	static float32x4_t loadFloat(const float* p) { return vld1q_f32(p); }
	static void storeFloat(float* p, float32x4_t x) { vst1q_f32(p, x); }
	static float32x4_t addFloat(float32x4_t a, float32x4_t b) { return vaddq_f32(a, b); }
	static float32x4_t divideFloat(float32x4_t a, float32x4_t b) { return vdivq_f32(a, b); }
	static uint32x4_t aboveFloat(float32x4_t a, float32x4_t b) { return vcgtq_f32(a, b); }
	static bool any(uint32x4_t mask) { return vmaxvq_u32(mask) != 0; }
	static float32x4_t keep(float32x4_t x, uint32x4_t mask) { return vreinterpretq_f32_u32(vandq_u32(vreinterpretq_u32_f32(x), mask)); }
};
}

const FrcKernels& frcKernelsNeon() { return Kernels<Neon>::table("neon"); }
#endif // FRC_NEON

const FrcKernels& frcKernelsC()
{
	static const FrcKernels kernels = { "c", plain::addRow, plain::sumRows, plain::average, plain::contrast,
		plain::slide<uint8_t>, plain::slide<uint16_t>, plain::mean<uint8_t>, plain::mean<uint16_t>, plain::meanFloat };
	return kernels;
}

const FrcKernels& frcKernels()
{
#ifdef FRC_X86
	const int cpu = instrset_detect();
	if (cpu >= ISET_AVX2)
		return frcKernelsAvx2();
	if (cpu >= ISET_SSE2)
		return frcKernelsSse2();
#endif
#ifdef FRC_NEON
	return frcKernelsNeon();
#else
	return frcKernelsC();
#endif
}
