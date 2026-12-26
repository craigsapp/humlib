//
// Programmer:    Wolfgang Drescher <drescher.wolfgang@gmail.com>
// Creation Date: Thu Jul 16 2026
// Filename:      tool-metweight.cpp
// URL:           https://github.com/craigsapp/humlib/blob/master/src/tool-metweight.cpp
// Syntax:        C++11; humlib
// vim:           syntax=cpp ts=3 noexpandtab nowrap
//
// Description:   Label the metric weight (strong/half-strong/weak) of note
//                attacks in **kern spines, derived algorithmically from the
//                time signature (see HumdrumFileContent::analyzeMetWeight).
//

#include "tool-metweight.h"
#include "tool-composite.h"
#include "Convert.h"

#include <sstream>

using namespace std;

namespace hum {

// START_MERGE


//////////////////////////////
//
// Tool_metweight::Tool_metweight -- Set the recognized options for the tool.
//

Tool_metweight::Tool_metweight(void) {
	define("f|full=b",         "print full text labels (strong/half-strong/weak/unclassified) instead of abbreviations");
	define("i|integer=b",      "print integer labels (3/2/1/0, a larger number is a stronger weight) instead of abbreviations");
	define("x|cdata=b",        "label the spine **cdata-metweight instead of **metweight");
	define("above=b",          "label the spine **adata-metweight to display the labels above the staff");
	define("k|kern-tracks=s",  "process only the specified kern spines");
	define("s|spine|spines=s", "process only the specified spines");
	define("n|null=b",         "always use the null token . for unclassified positions");
	define("t|tied=b",         "label secondary tied notes instead of giving them the null token .");
	define("r|rests=b",        "label rests instead of giving them the null token .");
	define("sustained=b",      "label sustained notes (null tokens and secondary tied notes) instead of giving them the null token .");
	define("c|color=b",        "add a **color spine with a color for each weight class after every **metweight spine");
	define("C|composite=b",    "add a **kern-comp spine (composite rhythm of all voices) below the voices and label only that spine");
}



//////////////////////////////
//
// Tool_metweight::run -- Do the main work of the tool.
//

bool Tool_metweight::run(HumdrumFileSet& infiles) {
	bool status = true;
	for (int i = 0; i < infiles.getCount(); i++) {
		status &= run(infiles[i]);
	}
	return status;
}

bool Tool_metweight::run(const string& indata, ostream& out) {
	HumdrumFile infile(indata);
	bool status = run(infile);
	if (hasAnyText()) {
		getAllText(out);
	} else {
		out << infile;
	}
	return status;
}

bool Tool_metweight::run(HumdrumFile& infile, ostream& out) {
	bool status = run(infile);
	if (hasAnyText()) {
		getAllText(out);
	} else {
		out << infile;
	}
	return status;
}

bool Tool_metweight::run(HumdrumFile& infile) {
	if (!infile.isValid()) {
		return false;
	}
	initialize();
	processFile(infile);
	return true;
}



//////////////////////////////
//
// Tool_metweight::initialize --
//

void Tool_metweight::initialize(void) {
	m_fullQ      = getBoolean("full");
	m_integerQ   = getBoolean("integer");
	m_cdataQ     = getBoolean("cdata");
	#ifdef __EMSCRIPTEN__
	// Display the labels as text below the staff in the browser.
	m_cdataQ = true;
	#endif
	m_aboveQ     = getBoolean("above");
	m_nullQ      = getBoolean("null");
	m_tiedQ      = getBoolean("tied");
	m_sustainedQ = getBoolean("sustained");
	if (m_sustainedQ) {
		m_tiedQ = true;
	}
	m_restsQ     = getBoolean("rests");
	m_colorQ     = getBoolean("color");
	m_compositeQ = getBoolean("composite");

	if (getBoolean("spine")) {
		m_spineTracks = getString("spine");
	} else if (getBoolean("kern-tracks")) {
		m_kernTracks = getString("kern-tracks");
	}
}



//////////////////////////////
//
// Tool_metweight::processFile -- Insert a **metweight spine after every
//    processed **kern spine, containing the metric weight of the current
//    note attack.  With -C only a composite spine is added below the
//    voices, and only that spine gets a **metweight spine.
//

void Tool_metweight::processFile(HumdrumFile& infile) {
	if (m_compositeQ) {
		addCompositeSpine(infile);
	}

	vector<HTp> voices;
	getVoices(voices, infile);
	if (voices.empty()) {
		// Nothing to label, but pass the input on unchanged.
		m_humdrum_text << infile;
		return;
	}

	infile.analyzeMetWeight();

	vector<vector<int>> results;
	fillVoiceResults(results, infile, voices);

	int format = FORMAT_ABBREVIATION;
	if (m_integerQ) {
		format = FORMAT_INTEGER;
	} else if (m_fullQ) {
		format = FORMAT_FULL;
	}

	// Insert each voice's spine right after its own track, processing from
	// last to first so that earlier (not-yet-processed) voices' track
	// numbers are not shifted by a later insertion.
	string exinterp = "**metweight";
	if (m_aboveQ) {
		exinterp = "**adata-metweight";
	} else if (m_cdataQ) {
		exinterp = "**cdata-metweight";
	}
	vector<string> tokens;
	for (int i = (int)voices.size() - 1; i >= 0; i--) {
		int track = voices[i]->getTrack();
		if (m_colorQ) {
			// Inserted first so that the **metweight spine inserted below
			// ends up between the voice and its **color spine.
			formatWeights(tokens, results[i], FORMAT_COLOR);
			infile.insertDataSpineAfter(track, tokens, ".", "**color");
		}
		formatWeights(tokens, results[i], format);
		infile.insertDataSpineAfter(track, tokens, ".", exinterp);
	}
	infile.createLinesFromTokens();

	// Enable usage in verovio (`!!!filter: metweight`)
	m_humdrum_text << infile;
}



//////////////////////////////
//
// Tool_metweight::addCompositeSpine -- -C option: replace the input with the
//    output of the composite tool, which adds a **kern-comp spine (the merged
//    rhythm of all voices) below the existing voices.  Without "-a" the
//    composite spine is prepended, which places it below the input voices in
//    the rendered score.
//

void Tool_metweight::addCompositeSpine(HumdrumFile& infile) {
	if (infile.getKernSpineStartList().empty()) {
		return;
	}

	stringstream composite;
	Tool_composite compositeTool;
	compositeTool.process("composite");
	compositeTool.run(infile, composite);
	infile.readString(composite.str());
}



//////////////////////////////
//
// Tool_metweight::getVoices -- The spines to label: with -C only the
//    composite spine, otherwise the **kern spines selected by -k or -s (all
//    of them when neither option is given).  The composite rhythm is always
//    built from all **kern spines, so -k/-s do not apply in that mode.
//

void Tool_metweight::getVoices(vector<HTp>& voices, HumdrumFile& infile) {
	voices.clear();

	if (m_compositeQ) {
		vector<HTp> spinestarts = infile.getKernLikeSpineStartList();
		for (int i = 0; i < (int)spinestarts.size(); i++) {
			if (*spinestarts[i] == "**kern-comp") {
				voices.push_back(spinestarts[i]);
			}
		}
		return;
	}

	int maxTrack = infile.getMaxTrack();

	m_selectedKernSpines.resize(maxTrack + 1); // +1 since track=0 is not used
	fill(m_selectedKernSpines.begin(), m_selectedKernSpines.end(), true);

	vector<HTp> kernspines = infile.getKernSpineStartList();

	// Calculate which input spines to process based on -k or -s option:
	if (!m_kernTracks.empty()) {
		vector<int> ktracks = Convert::extractIntegerList(m_kernTracks, (int)kernspines.size());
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

	for (int i = 0; i < (int)kernspines.size(); i++) {
		if (m_selectedKernSpines.at(kernspines[i]->getTrack())) {
			voices.push_back(kernspines[i]);
		}
	}
}



//////////////////////////////
//
// Tool_metweight::fillVoiceResults -- Calculate the metric weight class of
//    each selected **kern spine, one value per line.  Lines without a weight
//    (non-data lines, null tokens, tie continuations) get 0 and unlabeled
//    rests UNLABELED_REST, which are not weight classes; formatWeights()
//    turns the classes into spine tokens.
//

void Tool_metweight::fillVoiceResults(vector<vector<int>>& results, HumdrumFile& infile,
		const vector<HTp>& voices) {

	int lineCount = infile.getLineCount();
	results.clear();
	results.resize(voices.size());
	for (int v = 0; v < (int)voices.size(); v++) {
		results[v].resize(lineCount, 0);
	}

	for (int i = 0; i < lineCount; i++) {
		if (!infile[i].isData()) {
			continue;
		}
		for (int v = 0; v < (int)voices.size(); v++) {
			results[v][i] = getTokenWeightClass(infile, i, voices[v]->getTrack());
		}
	}
}



//////////////////////////////
//
// Tool_metweight::formatWeights -- Convert a voice's weight classes into the
//    tokens of one data spine.  Positions without a weight get the null
//    token ".", and so do unclassified positions when -n is given -- except
//    in the **color spine, where a null token would make a note or rest
//    keep the color of the previous note instead of leaving it uncolored.
//

void Tool_metweight::formatWeights(vector<string>& tokens, const vector<int>& weightClasses,
		int format) {

	bool colorQ = (format == FORMAT_COLOR);
	bool nullUnclassifiedQ = m_nullQ && !colorQ;

	tokens.clear();
	tokens.resize(weightClasses.size());
	for (int i = 0; i < (int)weightClasses.size(); i++) {
		int weightClass = weightClasses[i];
		if (colorQ && (weightClass == UNLABELED_REST)) {
			weightClass = WEIGHT_UNCLASSIFIED;
		}
		if ((weightClass <= 0) || (nullUnclassifiedQ && (weightClass == WEIGHT_UNCLASSIFIED))) {
			tokens[i] = ".";
		} else {
			tokens[i] = formatWeightClass(weightClass, format);
		}
	}
}



//////////////////////////////
//
// Tool_metweight::getTokenWeightClass -- Metric weight class of the track
//    on this line, or 0 if it has none.  The sub-spines of a split spine
//    share the metric position, so the first weight found is used.
//

int Tool_metweight::getTokenWeightClass(HumdrumFile& infile, int line, int track) {
	int trackClass = 0;
	for (int j = 0; j < infile[line].getFieldCount(); j++) {
		HTp token = infile.token(line, j);
		if (token->getTrack() != track) {
			continue;
		}
		int weightClass = getTokenWeightClass(token);
		if (weightClass > 0) {
			return weightClass;
		}
		if (weightClass == UNLABELED_REST) {
			trackClass = UNLABELED_REST;
		}
	}
	return trackClass;
}



//////////////////////////////
//
// Tool_metweight::getTokenWeightClass -- Metric weight class of a token,
//    as stored by analyzeMetWeight().  Grace notes, tie continuations
//    (without -t or --sustained) and null tokens (without --sustained) have no weight
//    at all (0), rests without -r are UNLABELED_REST; unrecognized
//    meters are WEIGHT_UNCLASSIFIED.
//

int Tool_metweight::getTokenWeightClass(HTp token) {
	if (token->isGrace()) {
		return 0;
	}

	if (token->isNull()) {
		if (!m_sustainedQ) {
			return 0;
		}
		HTp sustained = token->resolveNull();
		if (!m_restsQ && sustained && sustained->isRest()) {
			return UNLABELED_REST;
		}
	} else if (!m_restsQ && token->isRest()) {
		return UNLABELED_REST;
	} else if (!m_tiedQ && isTieContinuation(token)) {
		// The continuation of a tie is not a new attack, so it has no
		// metric weight of its own (-t restores labeling it anyway).
		return 0;
	}

	string weight = token->getValue("auto", "metweight");
	if (weight.empty()) {
		return 0;
	} else if (weight == "s") {
		return WEIGHT_STRONG;
	} else if (weight == "hs") {
		return WEIGHT_HALF_STRONG;
	} else if (weight == "w") {
		return WEIGHT_WEAK;
	}
	return WEIGHT_UNCLASSIFIED;
}



//////////////////////////////
//
// Tool_metweight::isTieContinuation -- True if every note of the token
//    continues a tie (a chord can also contain new attacks).
//

bool Tool_metweight::isTieContinuation(HTp token) {
	for (const string& note : token->getSubtokens()) {
		if (!Convert::isKernSecondaryTiedNote(note)) {
			return false;
		}
	}
	return true;
}



//////////////////////////////
//
// Tool_metweight::formatWeightClass -- Convert a weight class into one of
//    its token representations: the abbreviations used by the **metweight
//    spine by default, the full labels of -f, the integers of -i, or
//    the colors of the **color spine added by -c.
//

string Tool_metweight::formatWeightClass(int weightClass, int format) {
	switch (format) {

		case FORMAT_INTEGER:
			switch (weightClass) {
				case WEIGHT_STRONG:      return "3";
				case WEIGHT_HALF_STRONG: return "2";
				case WEIGHT_WEAK:        return "1";
				default:                 return "0";
			}

		case FORMAT_FULL:
			switch (weightClass) {
				case WEIGHT_STRONG:      return "strong";
				case WEIGHT_HALF_STRONG: return "half-strong";
				case WEIGHT_WEAK:        return "weak";
				default:                 return "unclassified";
			}

		case FORMAT_COLOR:
			switch (weightClass) {
				case WEIGHT_STRONG:      return "crimson";
				case WEIGHT_HALF_STRONG: return "orange";
				case WEIGHT_WEAK:        return "limegreen";
				default:                 return "black";
			}

		default:
			switch (weightClass) {
				case WEIGHT_STRONG:      return "s";
				case WEIGHT_HALF_STRONG: return "hs";
				case WEIGHT_WEAK:        return "w";
				default:                 return "u";
			}
	}
}


// END_MERGE

} // end namespace hum
