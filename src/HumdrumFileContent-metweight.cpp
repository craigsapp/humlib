//
// Programmer:    Wolfgang Drescher <drescher.wolfgang@gmail.com>
// Creation Date: Tue Dec 22 2026
// Filename:      HumdrumFileContent-metweight.cpp
// URL:           https://github.com/craigsapp/humlib/blob/master/src/HumdrumFileContent-metweight.cpp
// Syntax:        C++11; humlib
// vim:           syntax=cpp ts=3 noexpandtab nowrap
//
// Description:   Metric weight (strong/half-strong/weak/unclassified) of
//                the notes and rests in kern-like spines, stored as the
//                token parameter "auto"/"metweight" (s/hs/w/u).
//

#include "HumdrumFile.h"
#include "tool-meter.h"

using namespace std;

namespace hum {

// START_MERGE


//////////////////////////////
//
// HumdrumFileContent::analyzeMetWeight -- Store the metric weight of the
//    position of every data token (not on grace-note lines) in kern-like spines:
//    token->getValue("auto", "metweight") is s, hs, w or u.
//

void HumdrumFileContent::analyzeMetWeight(void) {
	if (m_analyses.m_metweight_analyzed) {
		return;
	}
	m_analyses.m_metweight_analyzed = true;

	// Tool_meter annotates the time signature and the position in the
	// measure (including pickups) of every attack; "-r" also covers rests.
	HumdrumFile& infile = static_cast<HumdrumFile&>(*this);
	Tool_meter meterTool;
	meterTool.process("meter -r");
	meterTool.run(infile);

	for (int i = 0; i < infile.getLineCount(); i++) {
		// A line without duration only holds grace notes.
		if (!infile[i].isData() || (infile[i].getDuration() == 0)) {
			continue;
		}
		for (int j = 0; j < infile[i].getFieldCount(); j++) {
			HTp token = infile.token(i, j);
			if (!token->isKernLike()) {
				continue;
			}
			token->setValue("auto", "metweight", getMetWeight(token));
		}
	}
}



//////////////////////////////
//
// HumdrumFileContent::getMetWeight -- Metric weight of a token, "u" if
//    its time signature is unknown.
//

string HumdrumFileContent::getMetWeight(HTp token) {
	int top = 0;
	int bot = 0;
	HumNum position;
	if (!getMeterPosition(token, top, bot, position)) {
		return "u";
	}
	return getMetWeight(top, bot, position);
}



//////////////////////////////
//
// HumdrumFileContent::getMeterPosition -- Time signature of a token and its
//    distance from the start of the measure in quarter notes.  Tool_meter
//    only annotates attacks and rests, so other tokens are placed relative
//    to the one before them.
//

bool HumdrumFileContent::getMeterPosition(HTp token, int& top, int& bot, HumNum& position) {
	HTp attack = token;
	while (attack && !attack->getValueBool("auto", "hasData")) {
		attack = attack->getPreviousToken();
	}
	if (!attack) {
		return false;
	}

	top = attack->getValueInt("auto", "numerator");
	bot = attack->getValueInt("auto", "denominator");
	position = HumNum(attack->getValue("auto", "q"));

	if ((attack != token) && (top > 0) && (bot > 0)) {
		position += token->getDurationFromStart() - attack->getDurationFromStart();
		HumNum measureDuration(top * 4, bot);
		position -= measureDuration * (position / measureDuration).getInteger();
	}
	return true;
}



//////////////////////////////
//
// HumdrumFileContent::getMetWeight -- Derive the metric weight
//    (strong/half-strong/weak/unclassified) of a position in the measure
//    from the time signature.  "position" is Tool_meter's "q": the
//    distance from the start of the measure in quarter notes.  It is
//    converted into "beat", a 0-indexed count of main beats (quarter note
//    in 4/4, dotted quarter in 6/8); a fractional beat (e.g. 1/3) is a
//    subdivision within a beat.
//
//    Algorithm: split "beat" into a whole main-beat index and a leftover
//    fraction.  Fraction 0 is a main beat: index 0 is strong, the beat
//    starting the second half of the measure (only if mainBeatCount is
//    even) is half-strong, every other main beat is weak.  A nonzero
//    fraction is only classified (weak) for a compound meter with
//    exactly 2 main beats (6/8), at its second/third eighth note
//    (fraction 1/3 or 2/3); everything else is left unclassified.
//

string HumdrumFileContent::getMetWeight(int top, int bot, HumNum position) {
	// Guard against an unset/unrecognized time signature (top or bot not
	// yet known, e.g. before the first *M interpretation in the file) or
	// a negative position (should not normally happen, but would break
	// the arithmetic below if it did).
	if ((top <= 0) || (bot <= 0) || (position < 0)) {
		return "u";
	}

	// How many main beats does this measure have, and is the meter
	// compound (does each main beat itself split into three)?  "multiple"
	// and "remainder" are just top divided/modulo 3, reused below to
	// test "is top a multiple of 3 that is greater than 3".
	int multiple = top / 3;
	int remainder = top % 3;
	bool compound = (bot >= 8) && (multiple > 1) && (remainder == 0);

	// Compound: 3 eighth notes per main beat, so top/3 main beats
	// (6/8 -> 2, 9/8 -> 3, 12/8 -> 4).  Simple: one main beat per counted
	// unit, so top main beats (4/4 -> 4, 3/4 -> 3, 6/4 -> 6).
	int mainBeatCount = compound ? multiple : top;
	if (mainBeatCount <= 0) {
		// Defensive: cannot happen for a valid time signature (top > 0),
		// but avoids a divide-by-zero-flavored mainBeatCount/2 below.
		return "u";
	}

	// Convert the quarter-note position into main beats.
	HumNum beat = position * HumNum(bot, 4);
	if (compound) {
		beat /= 3;
	}

	// Split "beat" (e.g. 4/3 for the second eighth note of the second
	// compound beat) into its whole main-beat index (1) and the
	// fraction of a beat left over (1/3).
	int mainBeatIndex = beat.getInteger();
	HumNum fraction = beat - HumNum(mainBeatIndex);

	// A main-beat position (no leftover fraction):
	if (fraction == 0) {
		if (mainBeatIndex == 0) {
			// The downbeat: always the strongest position of the measure.
			return "s";
		}
		if (((mainBeatCount % 2) == 0) && (mainBeatIndex == mainBeatCount / 2)) {
			// Exactly the main beat that starts the second half of the
			// measure (only exists when there is an even number of main
			// beats): the secondary/half-strong accent.
			return "hs";
		}
		if (mainBeatIndex < mainBeatCount) {
			// Any other in-range main beat: weak (e.g. beats 2 and 4 of
			// a 4/4 measure).
			return "w";
		}
		// mainBeatIndex >= mainBeatCount would mean the position is at or
		// past the end of the measure; not expected in practice, but
		// left unclassified rather than guessing a weight for it.
		return "u";
	}

	// A position between main beats (nonzero fraction, some subdivision
	// or syncopated offset).  Only give this a weight in the one case
	// where the subdivision is itself a genuinely counted part of the
	// meter: a compound meter with exactly 2 main beats (6/8), at the
	// second or third eighth note of a beat (fraction 1/3 or 2/3).
	if (compound && (mainBeatCount == 2) && ((fraction == HumNum(1, 3)) || (fraction == HumNum(2, 3)))) {
		return "w";
	}

	// Everything else (a simple meter's "and" of the beat, the eighth-note
	// subdivisions of 9/8 or 12/8, sixteenth notes and other deeper
	// subdivisions, syncopated offbeats): not a notated counting position
	// of this meter, so it is left unclassified.
	return "u";
}


// END_MERGE

} // end namespace hum
