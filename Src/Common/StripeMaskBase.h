#include "../Environments/Common.h"
#include <math.h>
#include "kernels.h"
#include <cstring>
#include <vector>

struct PatternStep {
	PatternStep() {};
	PatternStep(int _pos, int _val) : Pos(_pos), Length(_val) {};
	int Pos = 0;
	int Length = 0;
};

enum MaskMode {
	Lines,
	Patterns
};

class StripeMaskBase {
public:
	static const char* PluginName;

protected:
	StripeMaskBase(ICommonVideo* _child, const ICommonEnvironment& env, int _blksize, int _blksizev, int _overlap, int _overlapv, int _thr, int _comp, int _compv, int _str, bool _lines);
	~StripeMaskBase();
	void ProcessFrame(const ICommonFrame& src, const ICommonFrame& dst, const ICommonEnvironment& env);

private:
	// Rows of one frame; flags is 1 where the contrast reaches thr.
	struct Buffers
	{
		std::vector<BYTE> lineAvg;
		std::vector<BYTE> flags;
		std::vector<uint16_t> sums;
		std::vector<PatternStep> history;
		Buffers(int size) : lineAvg(size), flags(size), sums(size), history(size + 2) {} // +2 for the initial comparison entries
	};

	void CalcFrame(const BYTE* src, int srcPitch, BYTE* dst, int dstPitch, Buffers& buffers, BYTE strength, bool vertical);
	void CalcBandAvg(const BYTE* src, int pitch, int size, Buffers& buffers, int blk, bool vertical);
	void CalcContrast(Buffers& buffers, int size, int before, int after);
	void CalcBand(BYTE* dst, int dstPitch, int size, Buffers& buffers, int blk, BYTE strength, bool vertical);
	void MarkArea(BYTE* dst, int dstPitch, int patternStart, int patternEnd, BYTE strength, int blk, bool vertical);
	bool CompareHistory(PatternStep* history, int historySize, int length, int blk);

protected:
	ICommonVideo* source;
	const int blksize;
	const int blksizev;
	const int overlap;
	const int overlapv;
	const int thr;
	const int comp;
	const int compv;
	const int str;
	const bool lines;
	const FrcKernels& kernels;
};
