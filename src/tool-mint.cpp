//
// Programmer:    Wolfgang Drescher <drescher.wolfgang@gmail.com>
// Creation Date: Sat Jul 11 2026
// Filename:      tool-mint.cpp
// URL:           https://github.com/craigsapp/humlib/blob/master/src/tool-mint.cpp
// Syntax:        C++11; humlib
// vim:           syntax=cpp ts=3 noexpandtab nowrap
//
// Description:   Calculate melodic intervals (with diatonic interval quality)
//                between consecutive notes in **kern spines.  This is a
//                reimplementation of the "mint" tool from the original
//                Humdrum Toolkit.
//

#include "tool-mint.h"
#include "Convert.h"

using namespace std;

namespace hum {

// START_MERGE


//////////////////////////////
//
// Tool_mint::Tool_mint -- Set the recognized options for the tool.
//

Tool_mint::Tool_mint(void) {
	define("a|absolute=b",       "do not show the direction of the interval");
	define("c|compound=b",       "reduce compound intervals to simple intervals");
	define("d|diatonic=b",       "only display the diatonic interval number (no interval quality)");
	define("l|lowest=b",         "use the lowest note of a chord instead of the highest note");
	define("r|split-at-rests=b", "do not calculate intervals across rests");
	define("x|cdata=b",          "label the spine **cdata-mint instead of **mint");
	define("k|kern-tracks=s",    "process only the specified kern spines");
	define("s|spine|spines=s",   "process only the specified spines");
}



//////////////////////////////
//
// Tool_mint::run -- Do the main work of the tool.
//

bool Tool_mint::run(HumdrumFileSet& infiles) {
	bool status = true;
	for (int i = 0; i < infiles.getCount(); i++) {
		status &= run(infiles[i]);
	}
	return status;
}

bool Tool_mint::run(const string& indata, ostream& out) {
	HumdrumFile infile(indata);
	bool status = run(infile);
	if (hasAnyText()) {
		getAllText(out);
	} else {
		out << infile;
	}
	return status;
}

bool Tool_mint::run(HumdrumFile& infile, ostream& out) {
	bool status = run(infile);
	if (hasAnyText()) {
		getAllText(out);
	} else {
		out << infile;
	}
	return status;
}

bool Tool_mint::run(HumdrumFile& infile) {
	if (!infile.isValid()) {
		return false;
	}
	initialize();
	processFile(infile);
	return true;
}



//////////////////////////////
//
// Tool_mint::initialize --
//

void Tool_mint::initialize(void) {
	m_absoluteQ     = getBoolean("absolute");
	m_compoundQ     = getBoolean("compound");
	m_diatonicQ     = getBoolean("diatonic");
	m_lowestQ       = getBoolean("lowest");
	m_splitAtRestsQ = getBoolean("split-at-rests");
	m_cdataQ        = getBoolean("cdata");

	if (getBoolean("spines")) {
		m_spineTracks = getString("spines");
	} else if (getBoolean("kern-tracks")) {
		m_kernTracks = getString("kern-tracks");
	}
}



//////////////////////////////
//
// Tool_mint::processFile -- Add a **mint spine after every processed
//    **kern spine, containing the melodic interval between the current
//    note and the previous note attack in the same voice.
//

void Tool_mint::processFile(HumdrumFile& infile) {
	int maxTrack = infile.getMaxTrack();

	m_selectedKernSpines.resize(maxTrack + 1); // +1 since track=0 is not used
	fill(m_selectedKernSpines.begin(), m_selectedKernSpines.end(), true);

	// Calculate which input spines to process based on -k or -s option:
	if (!m_kernTracks.empty()) {
		vector<HTp> kernspines = infile.getKernSpineStartList();
		vector<int> ktracks = Convert::extractIntegerList(m_kernTracks, maxTrack);
		fill(m_selectedKernSpines.begin(), m_selectedKernSpines.end(), false);
		for (int i = 0; i < (int)ktracks.size(); i++) {
			int index = ktracks[i] - 1;
			if ((index < 0) || (index >= (int)kernspines.size())) {
				continue;
			}
			int track = kernspines.at(index)->getTrack();
			m_selectedKernSpines.at(track) = true;
		}
	} else if (!m_spineTracks.empty()) {
		fill(m_selectedKernSpines.begin(), m_selectedKernSpines.end(), false);
		infile.makeBooleanTrackList(m_selectedKernSpines, m_spineTracks);
	}

	for (int i = 0; i < infile.getLineCount(); i++) {
		printLine(infile[i]);
	}
}



//////////////////////////////
//
// Tool_mint::printLine -- Print the line with a **mint token after every
//    token of a processed **kern spine.  Mergers of the **mint subspines
//    are printed on a line of their own, since they must not be adjacent
//    to those of the **kern spine.
//

void Tool_mint::printLine(HumdrumLine& line) {
	if (!line.hasSpines()) {
		m_humdrum_text << line << '\n';
		return;
	}

	vector<string> fields;
	vector<string> mintMergers;
	bool mintMergerQ = false;

	int i = 0;
	while (i < line.getFieldCount()) {
		int track = line.token(i)->getTrack();
		vector<HTp> subspines;
		while ((i < line.getFieldCount()) && (line.token(i)->getTrack() == track)) {
			subspines.push_back(line.token(i++));
		}

		for (HTp token : subspines) {
			fields.push_back(*token);
		}
		addFollowingTokens(mintMergers, subspines, false);
		if (!subspines[0]->isKern() || !m_selectedKernSpines.at(track)) {
			continue;
		}
		for (HTp token : subspines) {
			fields.push_back(getMintToken(token));
			mintMergerQ = mintMergerQ || token->isMergeInterpretation();
		}
		addFollowingTokens(mintMergers, subspines, true);
	}

	printFields(fields);
	if (mintMergerQ) {
		printFields(mintMergers);
	}
}



//////////////////////////////
//
// Tool_mint::printFields --
//

void Tool_mint::printFields(const vector<string>& fields) {
	for (int i = 0; i < (int)fields.size(); i++) {
		m_humdrum_text << (i > 0 ? "\t" : "") << fields[i];
	}
	m_humdrum_text << '\n';
}



//////////////////////////////
//
// Tool_mint::addFollowingTokens -- Add the tokens that follow the given
//    subspine tokens of a track on the line for the **mint mergers: null
//    interpretations for the **kern spine, and the mergers for its **mint
//    spine (deferredQ).
//

void Tool_mint::addFollowingTokens(vector<string>& fields, const vector<HTp>& subspines, bool deferredQ) {
	for (int i = 0; i < (int)subspines.size(); i++) {
		HTp token = subspines[i];
		bool mergeQ = token->isMergeInterpretation();
		if (deferredQ && mergeQ) {
			fields.push_back(*token);
		} else if (token->isSplitInterpretation()) {
			fields.insert(fields.end(), 2, "*");
		} else if (token->isTerminateInterpretation()) {
			continue;
		} else if (mergeQ && (i > 0) && subspines[i-1]->isMergeInterpretation()) {
			continue; // merged into the previous subspine
		} else {
			fields.push_back("*");
		}
	}
}



//////////////////////////////
//
// Tool_mint::getMintToken -- Return the **mint token for a **kern token.
//

string Tool_mint::getMintToken(HTp token) {
	if (token->isData()) {
		return getIntervalToken(token);
	}
	if (token->isBarline()) {
		return *token;
	}
	if (token->isCommentLocal()) {
		return "!";
	}
	if (token->isExclusiveInterpretation()) {
		return m_cdataQ ? "**cdata-mint" : "**mint";
	}
	if (token->isSplitInterpretation() || token->isExchangeInterpretation() || token->isTerminateInterpretation()) {
		return *token;
	}
	if (token->isLabel() || token->isExpansionList()) {
		// thru labels have to be present in every spine
		return *token;
	}
	return "*";
}



//////////////////////////////
//
// Tool_mint::getIntervalToken -- Calculate the melodic interval token for
//    the given **kern token with respect to the previous note attack in
//    the same voice (spine/subspine).  Rests are transparent: the interval
//    is always calculated across intervening rests, using the last actual
//    pitch that was sounded.
//

string Tool_mint::getIntervalToken(HTp token) {
	if (token->isNull()) {
		return ".";
	}
	if (token->isRest()) {
		return "r";
	}

	int currPitch = getRepresentativeBase40Pitch(token);
	if (currPitch <= 0) {
		// tied continuation: no new interval to report
		return ".";
	}

	HTp prevToken = getPreviousAttackToken(token);
	if (!prevToken) {
		// first note of the voice or, with -r, first note after a rest
		return "[" + Convert::base40ToKern(currPitch) + "]";
	}

	int prevPitch = getRepresentativeBase40Pitch(prevToken);
	int interval = currPitch - prevPitch;

	string sign;
	if (!m_absoluteQ) {
		if (interval > 0) {
			sign = "+";
		} else if (interval < 0) {
			sign = "-";
		}
	}

	int absInterval = abs(interval);
	int diatonic = Convert::base40IntervalToDiatonic(absInterval) + 1;
	if (m_compoundQ && (diatonic > 8)) {
		// reduce to the range 2-8 to keep the octave
		diatonic = ((diatonic - 2) % 7) + 2;
	}

	if (m_diatonicQ) {
		return sign + to_string(diatonic);
	}

	return sign + getIntervalQuality(absInterval) + to_string(diatonic);
}



//////////////////////////////
//
// Tool_mint::getPreviousAttackToken -- Search backwards in the same voice
//    (spine/subspine) for the previous note attack, ignoring rests, nulls,
//    and tied continuations.  Returns NULL if no such note exists, or if
//    the -r option was given and a rest is found first.
//

HTp Tool_mint::getPreviousAttackToken(HTp token) {
	HTp current = token->getPreviousToken();
	while (current) {
		if (m_splitAtRestsQ && current->isData() && current->isRest()) {
			return NULL;
		}
		if (current->isData() && !current->isNull() && getRepresentativeBase40Pitch(current) > 0) {
			return current;
		}
		current = current->getPreviousToken();
	}
	return NULL;
}



//////////////////////////////
//
// Tool_mint::getRepresentativeBase40Pitch -- Return the base-40 pitch that
//    represents a (possibly chordal) **kern token: the highest pitch by
//    default, or the lowest pitch if the -l option was given.  The pitch
//    is negative if that note is a tied continuation.
//

int Tool_mint::getRepresentativeBase40Pitch(HTp token) {
	vector<int> pitches = m_lowestQ ? token->getBase40PitchesSortLH() : token->getBase40PitchesSortHL();
	for (int i = 0; i < (int)pitches.size(); i++) {
		if (pitches[i] != 0) {
			return pitches[i];
		}
	}
	return 0;
}



//////////////////////////////
//
// Tool_mint::getIntervalQuality -- Return the interval quality abbreviation
//    (P = perfect, M = major, m = minor, A = augmented, AA = doubly
//    augmented, d = diminished, dd = doubly diminished) for a base-40
//    interval magnitude.
//

string Tool_mint::getIntervalQuality(int base40interval) {
	switch (base40interval % 40) {
		case  0: return "P";  // unison
		case  1: return "A";
		case  2: return "AA";
		case  3: return "X";
		case  4: return "d";
		case  5: return "m";
		case  6: return "M";
		case  7: return "A";
		case  8: return "AA";
		case  9: return "X";
		case 10: return "d";
		case 11: return "m";
		case 12: return "M";
		case 13: return "A";
		case 14: return "AA";
		case 15: return "dd";
		case 16: return "d";
		case 17: return "P";
		case 18: return "A";
		case 19: return "AA";
		case 20: return "X";
		case 21: return "dd";
		case 22: return "d";
		case 23: return "P";
		case 24: return "A";
		case 25: return "AA";
		case 26: return "X";
		case 27: return "d";
		case 28: return "m";
		case 29: return "M";
		case 30: return "A";
		case 31: return "AA";
		case 32: return "X";
		case 33: return "d";
		case 34: return "m";
		case 35: return "M";
		case 36: return "A";
		case 37: return "AA";
		case 38: return "dd";
		case 39: return "d";
		default: return "X";
	}
}


// END_MERGE

} // end namespace hum
