#include "kernels_impl.hpp"

#ifdef FRC_X86
#include <immintrin.h>

namespace
{
struct Avx2
{
	static const int lanes = 8, bytes = 32;

	static __m128i load128(const void* p) { return _mm_loadu_si128(static_cast<const __m128i*>(p)); }
	static __m128i load64(const void* p) { return _mm_loadl_epi64(static_cast<const __m128i*>(p)); }

	static void add16(uint16_t* sums, const uint8_t* src)
	{
		__m256i* p = reinterpret_cast<__m256i*>(sums);
		_mm256_storeu_si256(p, _mm256_add_epi16(_mm256_loadu_si256(p), _mm256_cvtepu8_epi16(load128(src))));
	}
	static unsigned sum16(const uint8_t* src)
	{
		const __m128i s = _mm_sad_epu8(load128(src), _mm_setzero_si128());
		return unsigned(_mm_cvtsi128_si32(s) + _mm_extract_epi16(s, 4));
	}
	static unsigned sum8(const uint8_t* src) { return unsigned(_mm_cvtsi128_si32(_mm_sad_epu8(load64(src), _mm_setzero_si128()))); }

	static __m256i loadBytes(const uint8_t* p) { return _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p)); }
	static __m256i setBytes(uint8_t x) { return _mm256_set1_epi8(char(x)); }
	static __m256i minBytes(__m256i a, __m256i b) { return _mm256_min_epu8(a, b); }
	static __m256i maxBytes(__m256i a, __m256i b) { return _mm256_max_epu8(a, b); }
	static __m256i subBytes(__m256i a, __m256i b) { return _mm256_sub_epi8(a, b); }
	static void storeFlags(uint8_t* p, __m256i x, __m256i limit)
	{
		_mm256_storeu_si256(reinterpret_cast<__m256i*>(p),
			_mm256_and_si256(_mm256_cmpeq_epi8(_mm256_max_epu8(x, limit), x), _mm256_set1_epi8(1)));
	}

	static __m256i load(const uint8_t* p) { return _mm256_cvtepu8_epi32(load64(p)); }
	static __m256i load(const uint16_t* p) { return _mm256_cvtepu16_epi32(load128(p)); }
	static __m256i load(const uint32_t* p) { return _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p)); }
	static __m128i narrow(__m256i x) { return _mm_packus_epi32(_mm256_castsi256_si128(x), _mm256_extracti128_si256(x, 1)); }
	static void store(uint8_t* p, __m256i x)
	{
		const __m128i y = narrow(x);
		_mm_storel_epi64(reinterpret_cast<__m128i*>(p), _mm_packus_epi16(y, y));
	}
	static void store(uint16_t* p, __m256i x) { _mm_storeu_si128(reinterpret_cast<__m128i*>(p), narrow(x)); }
	static void store(uint32_t* p, __m256i x) { _mm256_storeu_si256(reinterpret_cast<__m256i*>(p), x); }
	static __m256i set(uint32_t x) { return _mm256_set1_epi32(int(x)); }
	static __m256i add(__m256i a, __m256i b) { return _mm256_add_epi32(a, b); }
	static __m256i sub(__m256i a, __m256i b) { return _mm256_sub_epi32(a, b); }
	static __m256i divide(__m256i a, __m256 b) { return _mm256_cvttps_epi32(_mm256_div_ps(_mm256_cvtepi32_ps(a), b)); }
	static __m256i zeroUnlessAbove(__m256i x, __m256i value, __m256i limit) { return _mm256_and_si256(x, _mm256_cmpgt_epi32(value, limit)); }

	static __m256 setFloat(float x) { return _mm256_set1_ps(x); }
	static __m256 loadFloat(const float* p) { return _mm256_loadu_ps(p); }
	static void storeFloat(float* p, __m256 x) { _mm256_storeu_ps(p, x); }
	static __m256 addFloat(__m256 a, __m256 b) { return _mm256_add_ps(a, b); }
	static __m256 divideFloat(__m256 a, __m256 b) { return _mm256_div_ps(a, b); }
	static __m256 aboveFloat(__m256 a, __m256 b) { return _mm256_cmp_ps(a, b, _CMP_GT_OQ); }
	static bool any(__m256 mask) { return _mm256_movemask_ps(mask) != 0; }
	static __m256 keep(__m256 x, __m256 mask) { return _mm256_and_ps(x, mask); }
};
}

const FrcKernels& frcKernelsAvx2() { return Kernels<Avx2>::table("avx2"); }
#endif // FRC_X86
