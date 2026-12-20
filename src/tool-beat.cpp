//
// Programmer:    Wolfgang Drescher <drescher.wolfgang@gmail.com>
// Creation Date: Fri Dec 13 08:08:00 UTC 2024
// Filename:      tool-beat.cpp
// URL:           https://github.com/craigsapp/humlib/blob/master/src/tool-beat.cpp
// Syntax:        C++11; humlib
// vim:           syntax=cpp ts=3 noexpandtab nowrap
//
// Description:   Analyzes **kern data and generates a rhythmic analysis
//

#include "tool-beat.h"
#include "Convert.h"
#include "HumRegex.h"

#include <iomanip>

using namespace std;

namespace hum {

// START_MERGE

//////////////////////////////
//
// Tool_beat::Tool_beat -- Set the recognized options for the tool.
//

Tool_beat::Tool_beat(void) {
	define("s|spine-tracks|spine|spines|track|tracks=s", "process only the specified spines");
	define("k|kern-tracks=s",                            "process only the specified kern spines");
	define("d|duration|dur=b",                           "display durations instead of beat positions");
	define("u|beatsize|rhythm=s:4",                      "beatsize (recip rhythmic value); default=4");
	define("f|float=b",                                  "floating-point beat values instead of rational numbers");
	define("D|digits=i:0",                               "number of digits after decimal point (with -f)");
	define("c|comma=b",                                  "display decimal points as commas (with -f)");
	define("t|tied|ties=b",                              "show beats of tied notes");
	define("r|rest=b",                                   "show beats of rests");
	define("full=b",                                     "show numbers on each slice");
}



//////////////////////////////
//
// Tool_beat::run -- Do the main work of the tool.
//

bool Tool_beat::run(HumdrumFileSet &infiles) {
	bool status = true;
	for (int i = 0; i < infiles.getCount(); i++) {
		status &= run(infiles[i]);
	}
	return status;
}

bool Tool_beat::run(const string &indata, ostream &out) {
	HumdrumFile infile(indata);
	bool status = run(infile);
	if (hasAnyText()) {
		getAllText(out);
	} else {
		out << infile;
	}
	return status;
}

bool Tool_beat::run(HumdrumFile &infile, ostream &out) {
	bool status = run(infile);
	if (hasAnyText()) {
		getAllText(out);
	} else {
		out << infile;
	}
	return status;
}

bool Tool_beat::run(HumdrumFile &infile) {
	initialize();
	processFile(infile);
	infile.createLinesFromTokens();
	return true;
}



//////////////////////////////
//
// Tool_beat::initialize --
//

void Tool_beat::initialize(void) {
	m_floatQ = getBoolean("float");
	m_digits = getInteger("digits");
	m_commaQ = getBoolean("comma");
	m_durationQ = getBoolean("duration");
	m_beatsize = getString("beatsize");
	m_restQ = getBoolean("rest");
	m_tiedQ = getBoolean("tied");
	m_fullQ = getBoolean("full");

	if (m_digits < 0) {
		m_digits = 0;
	}
	if (m_digits > 15) {
		m_digits = 15;
	}

	if (getBoolean("spine-tracks")) {
		m_spineTracks = getString("spine-tracks");
	} else if (getBoolean("kern-tracks")) {
		m_kernTracks = getString("kern-tracks");
	}
}



//////////////////////////////
//
// Tool_beat::processFile --
//

void Tool_beat::processFile(HumdrumFile& infile) {

	vector<HTp> kernspines = infile.getKernLikeSpineStartList();

	int maxTrack = infile.getMaxTrack();

	m_selectedKernSpines.resize(maxTrack + 1); // +1 is needed since track=0 is not used

	// By default, process all tracks:
	fill(m_selectedKernSpines.begin(), m_selectedKernSpines.end(), true);
	// Otherwise, select which **kern track, or spine tracks to process selectively:

	// Calculate which input spines to process based on -s or -k option:
	if (!m_kernTracks.empty()) {
		vector<int> ktracks = Convert::extractIntegerList(m_kernTracks, maxTrack);
		fill(m_selectedKernSpines.begin(), m_selectedKernSpines.end(), false);
		for (int i=0; i<(int)ktracks.size(); i++) {
			int index = ktracks[i] - 1;
			if ((index < 0) || (index >= (int)kernspines.size())) {
				continue;
			}
			int track = kernspines.at(ktracks[i] - 1)->getTrack();
			m_selectedKernSpines.at(track) = true;
		}
	} else if (!m_spineTracks.empty()) {
		infile.makeBooleanTrackList(m_selectedKernSpines, m_spineTracks);
	}

	string suffix = m_durationQ ? "dur" : "absb";
	string exinterp = "**cdata-" + suffix;
	
	for (HTp kernspine : kernspines) {
		int track = kernspine->getTrack();
		if (m_selectedKernSpines[track]) {
			vector<string> trackData = getTrackData(infile, track);
			infile.insertDataSpineAfter(track, trackData, ".", exinterp);
		}
	}

	// Enables usage in verovio (`!!!filter: beat`)
	m_humdrum_text << infile;
}



//////////////////////////////
//
// Tool_beat::getTrackData -- Create beat spine data
//

vector<string> Tool_beat::getTrackData(HumdrumFile& infile, int track) {
	vector<string> trackData;
	trackData.resize(infile.getLineCount());

	for (int i = 0; i < infile.getLineCount(); i++) {
		HumNum num;
		HLp line = infile.getLine(i);
		if (!line->hasSpines()) continue;		
		HTp token = getTrackToken(line, track);
		if (token == nullptr) continue;

		// If -d isset use token or line duration (depending on --full) as num
		if (m_durationQ) {
			num = m_fullQ ? line->getDuration() : token->getDurationToNoteEnd();
		} else {
			// Use duration from start as num
			num = token->getDurationFromStart();
		}

		if (num == -1) continue;

		// Use beatsize as basis for calculations
		HumNum beatsize = Convert::recipToDuration(m_beatsize);
		if (beatsize == 0) continue;
		num /= beatsize;

		string str = "";
		if (m_floatQ) {
			// Print floating-point beat values instead of rational numbers
			stringstream beatStream;
			if (m_digits) {
				beatStream << std::fixed << std::setprecision(m_digits) << num.getFloat();
				str = beatStream.str();
				// Remove trailing zeros, e.g. 4.00 -> 4
				str.erase(str.find_last_not_of('0') + 1);
				if (str.back() == '.') {
					str.pop_back();
				}
			} else {
				beatStream << num.getFloat();
				str = beatStream.str();
			}
			if (m_commaQ) {
				// Replace . with , when using -f
				HumRegex hre;
				hre.replaceDestructive(str, ",", "\\.");
			}
		} else {
			// Print two part HumNum as default option
			stringstream beatStream;
			num.printTwoPart(beatStream);
			str = beatStream.str();
		}

		if (token->isRest()) {
			// Add "r" suffix for rests
			str = str + "r";
		}

		trackData[i] = str;
	}

	return trackData;
}



//////////////////////////////
//
// Tool_beat::getTrackToken -- Select the token of a track (including
//     spine splits) with the highest display priority, the shortest one
//     on a tie.
//

HTp Tool_beat::getTrackToken(HLp line, int track) {
	HTp selected = nullptr;
	int selectedPriority = -1;
	for (int j = 0; j < line->getFieldCount(); j++) {
		HTp token = line->token(j);
		if (token->getTrack() != track) {
			continue;
		}
		int priority = getDisplayPriority(token);
		if (priority < 0) {
			continue;
		}
		if ((priority > selectedPriority) || ((priority == selectedPriority) &&
				(token->getDurationToNoteEnd() < selected->getDurationToNoteEnd()))) {
			selected = token;
			selectedPriority = priority;
		}
	}
	return selected;
}



//////////////////////////////
//
// Tool_beat::getDisplayPriority -- Note attacks before sustained notes
//     before rests before null tokens; -1 if the options hide the token.
//

int Tool_beat::getDisplayPriority(HTp token) {
	if (token->isNull()) {
		return m_fullQ ? 0 : -1;
	}
	if (token->isRest()) {
		return (m_restQ || m_fullQ) ? 1 : -1;
	}
	if (token->isSustainedNote()) {
		return (m_tiedQ || m_fullQ) ? 2 : -1;
	}
	return 3;
}


// END_MERGE

} // end namespace hum
