#include "StripeMaskBase.h"
#include <algorithm>

const char* StripeMaskBase::PluginName = "StripeMaskPass";

StripeMaskBase::StripeMaskBase(ICommonVideo* _child, const ICommonEnvironment& env, int _blksize, int _blksizev, int _overlap, int _overlapv, int _thr, int _comp, int _compv, int _str, bool _lines) :
	source(_child), blksize(_blksize), blksizev(_blksizev), overlap(_overlap), overlapv(_overlapv), thr(_thr), comp(_comp), compv(_compv), str(_str), lines(_lines), kernels(frcKernels())
{
	if (!_child->IsYUV() && !_child->IsY())
		env.ThrowError("clip must be Y or YUV format");
	if (blksize < 0)
		env.ThrowError("blksize must be 0 or above");
	if (blksizev < 0)
		env.ThrowError("blksizev must be 0 or above");
	if (blksize != 0 && (overlap < 0 || overlap >= blksize))
		env.ThrowError("overlap must be smaller than blksize");
	if (blksizev != 0 && (overlapv < 0 || overlapv >= blksizev))
		env.ThrowError("overlapv must be smaller than blksizev");
	if (thr < 0 || thr > 255)
		env.ThrowError("thr must be between 0 and 255");
	if (comp < 2 || comp > 5)
		env.ThrowError("Comp must be between 2 and 5");
	if (compv < 2 || compv > 5)
		env.ThrowError("CompV must be between 2 and 5");
	if (str < 0 || str > 255)
		env.ThrowError("Str must be between 0 and 255");

	// int b = _child.BitsPerSample();
	// vi.pixel_type = b == 8 ? VideoInfo::CS_Y8 : b == 10 ? VideoInfo::CS_Y10 : b == 12 ? VideoInfo::CS_Y12 : b == 14 ? VideoInfo::CS_Y14 : b == 16 ? VideoInfo::CS_Y16 : b == 32 ? VideoInfo::CS_Y32 : VideoInfo::CS_Y8;
}

StripeMaskBase::~StripeMaskBase()
{
}

void StripeMaskBase::ProcessFrame(const ICommonFrame& src, const ICommonFrame& dst, const ICommonEnvironment& env)
{
	const int width = source->Width();
	const int height = source->Height();

	const BYTE* srcp = src.GetReadPtr();
	int srcPitch = src.GetStride();

	BYTE* dstp = dst.GetWritePtr();
	const int dstPitch = dst.GetStride();
	memset(dstp, 0, static_cast<size_t>(dstPitch) * height);

	Buffers buffers(std::max(width, height));

	// Calculte current frame.
	if (blksize > 0)
	{
		CalcFrame(srcp, srcPitch, dstp, dstPitch, buffers, str, false);
	}
	if (blksizev > 0)
	{
		CalcFrame(srcp, srcPitch, dstp, dstPitch, buffers, str, true);
	}
}

void StripeMaskBase::CalcFrame(const BYTE* src, int srcPitch, BYTE* dst, int dstPitch, Buffers& buffers, BYTE strength, bool vertical)
{
	int blk = !vertical ? blksize : blksizev;
	int over = !vertical ? overlap : overlapv;
	int width = !vertical ? source->Width() : source->Height();
	int height = !vertical ? source->Height() : source->Width();
	// A legal block may still exceed a small frame dimension. Use the whole
	// dimension as one band instead of moving the source pointer before frame 0.
	blk = std::min(blk, height);
	over = std::min(over, blk - 1);
	int compBck = (!vertical ? comp : compv) / 2;
	int compFwd = ((!vertical ? comp : compv) - 1) / 2;

	int i = 0;
	while (i < height - over)
	{
		if (i >= height - blk)
		{
			i = height - blk;
		}
		CalcBandAvg(src + (!vertical ? srcPitch * i : i), srcPitch, width, buffers, blk, vertical);
		CalcContrast(buffers, width, compFwd, compBck);
		CalcBand(dst + (!vertical ? dstPitch * i : i), dstPitch, width, buffers, blk, strength, vertical);
		i += blk - over;
	}
}

// Calculates a band with the average value of each bar on the band.
// The result will be stored in lineAvg which must be defined with the right size.
// Allows calculating both horizontal and vertical bands.
void StripeMaskBase::CalcBandAvg(const BYTE* src, int pitch, int size, Buffers& buffers, int blk, bool vertical)
{
	BYTE* lineAvg = buffers.lineAvg.data();
	if (blk > 257)
	{
		// The sums do not fit into 16 bits.
		for (int i = 0; i < size; i++)
		{
			int Sum = 0;
			for (int j = 0; j < blk; j++)
			{
				Sum += vertical ? src[ptrdiff_t(pitch) * i + j] : src[ptrdiff_t(pitch) * j + i];
			}
			lineAvg[i] = Sum / blk;
		}
		return;
	}

	uint16_t* sums = buffers.sums.data();
	if (!vertical)
	{
		memset(sums, 0, size * sizeof(uint16_t));
		for (int j = 0; j < blk; j++)
		{
			kernels.addRow(sums, src + ptrdiff_t(pitch) * j, size);
		}
	}
	else
	{
		kernels.sumRows(sums, src, pitch, size, blk);
	}
	kernels.average(lineAvg, sums, size, blk);
}

// Flags the positions where the largest and smallest of the values around it differ by at least thr.
// Positions too close to an end for that count as a contrast of 0.
void StripeMaskBase::CalcContrast(Buffers& buffers, int size, int before, int after)
{
	BYTE* flags = buffers.flags.data();
	memset(flags, thr == 0, size);
	const int count = size - before - after;
	if (count > 0)
	{
		kernels.contrast(flags + before, buffers.lineAvg.data(), count, before + after + 1, thr);
	}
}

// Lightens the mask with the contrast between values.
// From the contrast lines, find and mark regular patterns
void StripeMaskBase::CalcBand(BYTE* dst, int dstPitch, int size, Buffers& buffers, int blk, BYTE strength, bool vertical)
{
	const BYTE* flags = buffers.flags.data();
	// Position of the next flag with this value, size if there is none.
	auto next = [flags, size](int i, int value)
	{
		const void* found = i < size ? memchr(flags + i, value, size - i) : nullptr;
		return found ? int(static_cast<const BYTE*>(found) - flags) : size;
	};

	if (lines)
	{
		// Mark line contrasts.
		for (int start = next(0, 1); start < size;)
		{
			const int end = next(start, 0);
			MarkArea(dst, dstPitch, start, end, strength, blk, vertical);
			start = next(end, 1);
		}
		return;
	}

	// Alternate between 'on' and 'off' after binarizing contrasts, then scan for alternating states patterns.
	PatternStep* history = buffers.history.data();
	bool Alt = false;
	int AltPos = 0;
	history[0] = PatternStep(0, 0);
	history[1] = PatternStep(0, 0);
	int hLength = 2;
	int PatternStart = -1;
	int PatternEnd = -1;
	int PatternLength = 0; // 0=no pattern, 2=single-stripe pattern, 4=double-stripe pattern

	for (int i = next(0, 1); i < size; i = next(i + 1, !Alt))
	{
		// Build history of alternating states.
		Alt = !Alt;
		history[hLength++] = PatternStep(i, i - AltPos);
		AltPos = i;

		// Look through history to find patterns.
		if (!Alt && PatternLength == 0)
		{
			// 2 last alt match 2 previous ones, or 4 last alt match 4 previous ones.
			if (hLength >= 8)
			{
				PatternLength = CompareHistory(history, hLength, 4, blk) ? 4 : 0;
			}
			if (PatternLength == 0 && hLength >= 4)
			{
				PatternLength = CompareHistory(history, hLength, 2, blk) ? 2 : 0;
			}
			if (PatternLength > 0)
			{
				PatternStart = history[std::max(0, hLength - PatternLength * 2 - 2)].Pos;
			}
		}
		else if (PatternLength > 0 && !CompareHistory(history, hLength, PatternLength, blk))
		{
			// Once pattern is detected, detect when pattern breaks.
			PatternEnd = history[hLength - 3].Pos;
			PatternLength = 0;
			if (hLength > 6) // if hLength=6, 0-1 is blank, 2-3 is 'pattern start' and 4-5 is pattern break.
			{
				MarkArea(dst, dstPitch, PatternStart, PatternEnd, strength, blk, vertical);
			}
		}
		// If 2 full blocks are continuous white, mark it.
		if (!Alt && history[hLength - 1].Length > blk * 2)
		{
			MarkArea(dst, dstPitch, history[hLength - 2].Pos, i, strength, blk, vertical);
		}
	}

	if (PatternLength > 0)
	{
		MarkArea(dst, dstPitch, PatternStart, history[hLength - 1].Pos, strength, blk, vertical);
	}
}

void StripeMaskBase::MarkArea(BYTE* dst, int dstPitch, int patternStart, int patternEnd, BYTE strength, int blk, bool vertical)
{
	if (patternEnd <= patternStart)
	{
		return;
	}
	const int rowStart = vertical ? patternStart : 0;
	const int rowEnd = vertical ? patternEnd : blk;
	const int left = vertical ? 0 : patternStart;
	const int width = vertical ? blk : patternEnd - patternStart;
	for (int y = rowStart; y < rowEnd; y++)
	{
		memset(dst + ptrdiff_t(dstPitch) * y + left, strength, width);
	}
}

bool StripeMaskBase::CompareHistory(PatternStep* history, int hLength, int length, int blk)
{
	PatternStep* Item1 = &history[hLength - 1];
	PatternStep* Item2 = Item1 - length;
	for (int i = 0; i < length; i++)
	{
		// Maximum pattern step is blksize*2
		if (Item1->Length > blk * 2 || Item2->Length > blk * 2)
		{
			return false;
		}
		else if (abs(Item1->Length - Item2->Length) > (Item2->Length <= 4 ? 1 : Item2->Length <= 8 ? 2 : Item2->Length <= 16 ? 3 : 4))
		{
			return false;
		}
		Item1--;
		Item2--;
	}
	return true;
}
