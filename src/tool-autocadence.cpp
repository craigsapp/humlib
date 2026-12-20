//
// Programmer:    Craig Stuart Sapp <craig@ccrma.stanford.edu>
// Creation Date: Sun Feb 16 13:22:15 PST 2025
// Last Modified: Tue Sep  8 18:40:00 CEST 2026
// Filename:      tool-autocadence.cpp
// URL:           https://github.com/craigsapp/humlib/blob/master/src/tool-autocadence.cpp
// Syntax:        C++11; humlib
// vim:           ts=3 noexpandtab nowrap
//
// Description:   Automatic detection of cadences in Renaissance music.
//

/*
 * Documentation:
 *

https://github.com/HCDigitalScholarship/intervals/blob/main/crim_intervals/data/cadences/CVFLabels.csv

Syntax:

* comma + space separate the slices

* each slice starts with a harmonic interval between two voices

* all intervals are diatonic without quality

* harmonic intervals are negative if the voice that is on a lower
  staff in the score is actually higher in pitch

* _ the underscore separates harmonic intervals from the melodic
  intervals in that slice

* : the colon separates the melodic interval of the lower voice
  (lower on the page) from the higher voice

* since we don't care about melodic intervals after the perfection,
  the last slice is always just a single harmonic interval

* D only appears after harmonic fourths, and it means that the
  fourth is a dissonant fourth. In this system, a fourth is dissonant
  if it's against the lowest pitch in the texture, even if that lowest
  pitch isn't in the pair being analyzed. I believe our dissonance
  classifier also has this requirement though, so you probably don't
  need the fourths as it will be enough to know that a fourth was
  labeled a suspension.

It would be cool if there were an option to have the full cadential
voice function names, but the single letters are probably the best
default. Logically there would be 24, but not all of them are
possible so there are only 15. Here's the meaning:

Realized Cadential Voice Functions (uppercase letters):
	C - Cantizans
	A - Altizans
	T - Tenorizans
	B - Bassizans (I believe Meier spells it Basizans but that looks wrong to me)
	L - Leaping Contratenor
	P - Plagal Bassizans
	S - Sestizans
	Q - Quintizans

Evaded Cadential Voice Functions (lowercase letters):
	c - Evaded Cantizans
	a - Evaded Altizans
	t - Evaded Tenorizans
	b - Evaded Bassizans
	u - Evaded Bassizans (down third)

Abandoned Cadential Voice Functions (also lowercase letters):
	x - Abandoned Bassizans
	y - Abandoned Cantizans
	z - Abandoned Tenorizans


Example, an unornamented clausula vera:

"^7_1:-2, 6_-2:2, 8",T,C

Since only starting points that got a suspension label from the dissonant filter
are used, we know that the "7" above was the dissonant part of a suspension.

7_1:-2 = slice interval is a seventh with the lower voice staying on the
same pitch, and the upper voice going down a second (so the next harmonic
interval will be 6.

With dissonance analysis, instead look for a suspension where the
"s" and "g" (patient and agent) dissonance types form a seventh,
and then the two-voice pattern from those two voices goes on to be
7_1:-2, 6_-2:2, 8.
*/

#include "tool-autocadence.h"
#include "tool-dissonant.h"
#include "tool-extremis.h"
#include "tool-metpos.h"
#include "tool-pliner.h"
#include "Convert.h"
#include "HumRegex.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <iterator>

using namespace std;

namespace hum {

// START_MERGE


/////////////////////////////////
//
// Tool_autocadence::Tool_autocadence -- Set the recognized options for the tool.
//

Tool_autocadence::Tool_autocadence(void) {
	define("c|color-cadence-notes=b",    "Color cadence formula notes that match");
	define("C|color-triad-roots=s:salmon", "Color triad analysis root analysis");
	define("d|show-formula-index=b",     "Append formula index after CVF label");
	define("e|even-note-spacing=b",      "Compress notation as much as possible");
	define("ii|include-intervals=b",     "Display interval strings for notes in score (no further analysis)");
	define("l|lowest=b",                 "Use fourth above lowest note for dissonance label instead of suspensions");
	define("m|matches=b",                "Give list of matching sequences only");
	define("p|pitches=b",                "Display extracted base-7 pitches only");
	define("r|regex=b",                  "Display table of cadence formula regexes");
	define("rep|repeat=b",               "Allow repeated note in CVF");
	define("s|sequences=b",              "Give list of extracted sequences only");
	define("B|no-back-highlight=b",      "Do not color start of sustain note at start of cadence definition");
	define("I|intervals-only=b",         "Display interval strings for notes in score (no further analysis)");
	define("S|do-not-show-suspensions=b","Do not show suspensions/agents");
	define("color=s:dodgerblue",         "Color cadence formula notes with given color");
	define("count|match-count=b",        "Return number of cadence formulas that match");
	define("i|info=b",                   "Show only information not score");
	define("t|cadence-table=b",          "Show a table of the counts of each cadence label");
	define("a|authentic-labels=i:1",     "Authentic strength labels (default 1): 0=skip semplici/plagal, 1=text, 2=text+attenuated, 3=decimal, 4=decimal+attenuated");

	define("M|analytic-markup|markup=b", "Show melodic interval to last note");
	define("L|last-melody=b",            "Show melodic interval to last note");
	define("root=b",                     "Show triadic root sonority");
	define("Q|quality=b",                "Show triadic quality sonority");
}



/////////////////////////////////
//
// Tool_autocadence::run -- Do the main work of the tool.
//

bool Tool_autocadence::run(HumdrumFileSet& infiles) {
	// Input may continue in later file sets (command-line stream), so
	// accumulate -t counts and print the table once in finally().
	m_deferTableQ = true;
	bool status = true;
	for (int i=0; i<infiles.getCount(); i++) {
		status &= run(infiles[i]);
	}
	return status;
}


bool Tool_autocadence::run(const string& indata, ostream& out) {
	HumdrumFile infile(indata);
	bool status = run(infile);
	if (hasAnyText()) {
		getAllText(out);
	} else {
		out << infile;
	}
	return status;
}


bool Tool_autocadence::run(HumdrumFile& infile, ostream& out) {
	bool status = run(infile);
	if (hasAnyText()) {
		getAllText(out);
	} else {
		out << infile;
	}
	return status;
}


bool Tool_autocadence::run(HumdrumFile& infile) {
	initialize();
	processFile(infile);
	return true;
}



//////////////////////////////
//
// Tool_autocadence::initialize --  Initializations that only have to be done once
//    for all HumdrumFile segments.
//

void Tool_autocadence::initialize(void) {

	m_color                    =  getString("color");
	m_colorQ                   =  getBoolean("color-cadence-notes");
	m_triadColor               =  getString("color-triad-roots");
	m_countQ                   =  getBoolean("match-count");
	m_evenNoteSpacingQ         =  getBoolean("even-note-spacing");
	m_intervalsOnlyQ           =  getBoolean("intervals-only");
	m_intervalsQ               =  getBoolean("include-intervals");
	m_matchesQ                 =  getBoolean("matches");
	m_nobackQ                  = !getBoolean("no-back-highlight");
	m_printRawDiatonicPitchesQ =  getBoolean("pitches");
	m_printSequenceInfoQ       =  getBoolean("sequences");
	m_regexQ                   =  getBoolean("regex");
	m_showFormulaIndexQ        =  getBoolean("show-formula-index");
	m_repeatQ                  =  getBoolean("repeat");
	m_infoQ                    =  getBoolean("info");
	m_tableQ                   =  getBoolean("cadence-table");
	m_authenticLabels          =  getInteger("authentic-labels");
	if ((m_authenticLabels < 0) || (m_authenticLabels > 4)) {
		m_authenticLabels = 1;
	}
	m_lowestQ                  =  getBoolean("lowest");
	m_showSuspensionsQ         = !getBoolean("do-not-show-suspensions");
	m_markupQ                  =  getBoolean("analytic-markup");
	m_lastQ                    =  getBoolean("last-melody");
	m_rootQ                    =  getBoolean("root");
	m_qualityQ                 =  getBoolean("quality");

	if (m_markupQ) {
		m_lastQ    = true;
		m_rootQ    = true;
		m_qualityQ = true;
	}
	if (m_rootQ || m_qualityQ) {
		m_triadQ   = true;
	}

	// The cadence tables (including the compiled regexes) do not depend on
	// the options, so build them only once rather than for every input file.
	if (m_definitions.empty()) {
		prepareCadenceDefinitions();
		prepareCadenceLabels();
		prepareCvfNames();
		prepareDissonanceNames();
	}
}



//////////////////////////////
//
// Tool_autocadence::finally -- Print the cadence-type table (-t) after
//     all input files from a file set/stream have been processed.
//

void Tool_autocadence::finally(void) {
	if (m_tableQ && m_deferTableQ) {
		printCadenceTable();
	}
}



//////////////////////////////
//
// Tool_autocadence::processFile --
//

void Tool_autocadence::processFile(HumdrumFile& infile) {
	m_info.str("");
	if (!m_deferTableQ) {
		m_cadenceTypeCounts.clear();
	}
	prepareMeasureNumbers(infile);
	m_root.resize(infile.getLineCount());

	fillInLastMelodicInterval(infile);
	fillInMajorMinor(infile);

	// fill m_pitches and m_lowestPitch and m_lowestPitchIndex
	preparePitchInfo(infile);
	if (m_printRawDiatonicPitchesQ) {
		printExtractedPitchInfo(infile);
		return;
	}

	// identify dissonances
	prepareDissonances(infile);

	// Closing rests must be marked before interval pairings are built,
	// so a simultaneous close-to-rest counts as an observation.
	infile.analyzeClosingRests();

	// fill m_intervals
	prepareIntervalInfo(infile);
	if (m_intervalsOnlyQ) {
		printExtractedIntervalInfo(infile);
		return;
	}

	// fill m_sequences
	prepareIntervalSequences(infile);
	if (m_printSequenceInfoQ) {
		printSequenceInfo();
		return;
	}

	// identify cadences
	searchIntervalSequences();
	if (!m_infoQ) {
		if (m_matchesQ) {
			printSequenceMatches();
			return;
		} else if (m_countQ) {
			printMatchCount();
			return;
		}
	}

	m_plagalArrival.clear();
	if (m_authenticLabels != 0) {
		prepareCadenzeSempliciAnalyses(infile);
		// Uses the extremis bass line prepared above.
		preparePlagalCadences(infile);
	}

	// -i: info lines of earlier input files (all output is printed after
	// the last file, so they must survive this file's score output).
	string previousInfo = m_infoQ ? m_humdrum_text.str() : "";

	// markup score with matches and CVF
	markupScore(infile);
	printScore(infile);
	if (m_tableQ) {
		// Cadence-type counts are collected while printing the score.
		if (m_deferTableQ) {
			// Counts accumulate across all input files; the table is
			// printed once in finally().
			m_humdrum_text.str("");
		} else {
			// Single-file use (such as !!!filter: autocadence -t).
			printCadenceTable();
		}
		return;
	}

	if (m_infoQ) {
		m_humdrum_text.str("");
		m_humdrum_text << previousInfo << m_info.str();
	}

}


//////////////////////////////
//
// Tool_autocadence::prepareMeasureNumbers -- Measure number of each line
//     (for -i).  A barline without a number (some scores number only the
//     first barline) is counted as the previous measure number plus one.
//     Lines before the first barline are -1.
//

void Tool_autocadence::prepareMeasureNumbers(HumdrumFile& infile) {
	m_barnum.assign(infile.getLineCount(), -1);
	int current = -1;
	for (int i=0; i<infile.getLineCount(); i++) {
		if (infile[i].isBarline()) {
			int number = infile.getMeasureNumber(i);
			if (number >= 0) {
				current = number;
			} else {
				current = (current < 0) ? 1 : current + 1;
			}
		}
		m_barnum[i] = current;
	}
}



//////////////////////////////
//
// Tool_autocadence::fillInMajorMinor -- Set up the triad analysis of the
//     file.  --root and -q print every line, so all lines are analyzed now.
//     Otherwise each line is analyzed when first read with getTriadRoot()
//     or getTriadQuality(), since only a few places need it (Plagal
//     candidates and the Cadenze Semplici major-sonority test).
//

void Tool_autocadence::fillInMajorMinor(HumdrumFile& infile) {
	m_root.assign(infile.getLineCount(), "");
	m_quality.assign(infile.getLineCount(), "");
	m_triadDone.assign(infile.getLineCount(), false);

	m_triadOptions.clear();
	m_triadOptions["pitches"] = false; // show list of pitches
	m_triadOptions["class"] = false; // show list of unique pitch classes
	m_triadOptions["rest"] = false;  // include rest
	m_triadOptions["low"] = false;   // sort pitches from low to high
	m_triadOptions["partial"] = true; // include incomplete triads (major/minor thirds)

	if (m_triadQ) {
		for (int i=0; i<infile.getLineCount(); i++) {
			prepareTriad(infile, i);
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::prepareTriad -- Analyze the triad on a line, if not
//     done yet.
//

void Tool_autocadence::prepareTriad(HumdrumFile& infile, int line) {
	if (m_triadDone.at(line)) {
		return;
	}
	m_triadDone[line] = true;
	string inversion;
	infile[line].getTriadicQuality(infile, line, m_quality[line], m_root[line],
			inversion, m_triadOptions);
	if (m_root[line].empty()) {
		m_root[line] = ".";
	}
	if (!m_quality[line].empty()) {
		infile[line].setValue("auto", "quality", m_quality[line]);
		infile[line].setValue("auto", "root", m_root[line]);
		infile[line].setValue("auto", "inversion", inversion);
	}
}



//////////////////////////////
//
// Tool_autocadence::getTriadRoot -- The --root observation for a line,
//     such as "F" (major), "g" (minor) or "." (none).
//

const string& Tool_autocadence::getTriadRoot(HumdrumFile& infile, int line) {
	prepareTriad(infile, line);
	return m_root[line];
}



//////////////////////////////
//
// Tool_autocadence::getTriadQuality -- The triad quality for a line,
//     such as "M", "m", "-m" or "" (none).
//

const string& Tool_autocadence::getTriadQuality(HumdrumFile& infile, int line) {
	prepareTriad(infile, line);
	return m_quality[line];
}



//////////////////////////////
//
// Tool_autocadence::printScore -- Print the final analysis and markup (if any).
//

void Tool_autocadence::printScore(HumdrumFile& infile) {
	infile.createLinesFromTokens();

	prepareAbbreviations(infile);
	vector<HTp> kspines;
	infile.getKernSpineStartList(kspines);
	int kcount = (int)kspines.size();
	if (!m_intervalsQ) {
		kcount = 0;
	}
	bool m_hasTriadColor = false;

	for (int i=0; i < infile.getLineCount(); i++) {
		if (!infile[i].hasSpines()) {
			m_humdrum_text << infile[i] << endl;
			continue;
		}
		if (m_triadQ) {
			if (infile[i].isManipulator()) {
				HTp token = infile[i].token(0);
				if (token->substr(0, 2) == "**") {
					m_humdrum_text << "**cdata-triad\t";
				} else if (*token == "*-") {
					m_humdrum_text << "*-\t";
				} else {
					m_humdrum_text << "*\t";
				}
			} else if (infile[i].isInterpretation()) {
				if (!m_hasTriadColor) {
					m_humdrum_text << "*color:" << m_triadColor << "\t";
					m_hasTriadColor = true;
				} else {
					m_humdrum_text << "*\t";
				}
			} else if (infile[i].isBarline()) {
				m_humdrum_text << infile[i].token(0) << "\t";
			} else if (infile[i].isCommentLocal()) {
				m_humdrum_text << "!\t";
			} else if (infile[i].isData()) {
				
			} else {
				m_humdrum_text << "ERROR\t";
			}
		}

		if (infile[i].isManipulator()) {
			printIntervalManipulatorLine(infile, i, kcount);
		} else if (infile[i].isData()) {
			printIntervalDataLineScore(infile, i, kcount);
		} else if (infile[i].isBarline()) {
			string bartok = *infile.token(i, 0);
			printIntervalLine(infile, i, kcount, bartok);
		} else if (infile[i].isCommentLocal()) {
			printIntervalLine(infile, i, kcount, "!");
		} else if (infile[i].isInterpretation()) {
			string tok = "*";;
//			if (!m_hasTriadColor) {
//				m_humdrum_text << "*colorA:" << m_triadColor << "\t";
//				m_hasTriadColor = true;
//			} else {
//				tok = "*\t";
//			}
			printIntervalLine(infile, i, kcount, tok);
		} else {
			m_humdrum_text << "ERROR2";
		}

	}

	if (m_colorQ) {
		m_humdrum_text << "!!!RDF**kern: " << m_marker << " = marked note, color=" << m_color << endl;
	}
	if (m_hasSuspensionMarkersQ) {
		m_humdrum_text << "!!!RDF**kern: " << m_suspensionMarker << " = marked note, color=" << m_suspensionColor << endl;
	}
	if (m_evenNoteSpacingQ) {
		m_humdrum_text << "!!wverovio: evenNoteSpacing" << endl;
	}

	if (m_regexQ) {
		printRegexTable();
	}
}



////////////////////////////////
//
// Tool_autocadence::getTriadData --
//

string Tool_autocadence::getTriadData(HumdrumFile& infile, int line) {
	string output;
	if (m_rootQ) {
		const string& root = getTriadRoot(infile, line);
		if (root.empty()) {
			output += ".";
		} else {
			output += root;
		}
	}
	return output;
}



//////////////////////////////
//
// Tool_autocadence::printRegexTable --
//

void Tool_autocadence::printRegexTable(void) {

	// pair::first: index into m_definitions;
	// pair::second: occurrence count for given cadence in score.
	set<int> definitionList;
	prepareDefinitionList(definitionList);

	if (definitionList.empty()) {
		m_humdrum_text << "!!@@BEGIN: PREHTML" << endl;
		m_humdrum_text << "!!@CONTENT: <i style='color:red'>No cadences found in music</i>" << endl;
		m_humdrum_text << "!!@@END: PREHTML" << endl;
		return;
	}

	m_humdrum_text << "!!@@BEGIN: PREHTML" << endl;
	m_humdrum_text << "!!@CONTENT:" << endl;
	m_humdrum_text << "!! <table class=regex>" << endl;

	m_humdrum_text << "!! <tr>" << endl;
	m_humdrum_text << "!! <th class=lcvf title='lower cadence vocal function'>LCVF</th>" << endl;
	m_humdrum_text << "!! <th class=ucvf title='upper cadence vocal function'>UCVF</th>" << endl;
	m_humdrum_text << "!! <th class=name title='cadence name (abbreviation)'>Name</th>" << endl;
	m_humdrum_text << "!! <th class='index' title='cadence enumeration'>Index</th>" << endl;
	m_humdrum_text << "!! <th title='regular expression definition for cadence formula'>Cadence formula</th>" << endl;
	m_humdrum_text << "!! </tr>" << endl;

	for (int index : definitionList) {
		printDefinitionRow(index);
	}

	m_humdrum_text << "!! </table>" << endl;
	m_humdrum_text << "!!@@END: PREHTML" << endl;

}



//////////////////////////////
//
// Tool_autocadence::printDefinitionRow --
//

void Tool_autocadence::printDefinitionRow(int index) {
	if (index > (int)m_definitions.size() - 1) {
		cerr << "ERROR: definition index out of range: " << index << endl;
		cerr << "Maximum value is " << (m_definitions.size() - 1) << endl;
		return;
	}
	auto& def = m_definitions.at(index);

	m_humdrum_text << "!! <tr>" << endl;

	string nameL = m_functionNames[def.m_funcL];
	string nameU = m_functionNames[def.m_funcU];

	m_humdrum_text << "!! <td class=lcvf";
	if (!nameL.empty()) {
		m_humdrum_text << " title='" << nameL << "'";
	}
	m_humdrum_text << ">" << def.m_funcL << "</td>" << endl;


	m_humdrum_text << "!! <td class=ucvf";
	if (!nameU.empty()) {
		m_humdrum_text << " title='" << nameU << "'";
	}
	m_humdrum_text << ">" << def.m_funcU << "</td>" << endl;

	m_humdrum_text << "!! <td class=name>" << def.m_name  << "</td>" << endl;
	m_humdrum_text << "!! <td class=index>" << index << "</td>" << endl;
	m_humdrum_text << "!! <td class=definition>" << def.m_regex << "</td>" << endl;

	m_humdrum_text << "!! </tr>" << endl;

	string style = R"(!! <style>
!! table.regex tr:hover { background: orange; }
!! table.regex {
!!    border-collapse: collapse;
!!    border: 1px solid orange;
!!    margin-top: 40px;
!!    margin-left: auto;
!!    margin-right: auto;
!!    max-width: 800px;
!! }
!! table.regex td.definition {
!!    word-spacing: 5px;
!!    padding-left: 30px;
!!    text-indent: -30px;
!! }
!! table.regex td.lcvf,
!! table.regex td.ucvf,
!! table.regex td.name {
!!    text-align: center;
!!    cursor: help;
!! }
!! table.regex th {
!!    vertical-align: top;
!!    background-color: bisque;
!!    padding-right: 10px;
!!    text-align: left;
!! }
!! table.regex td {
!!    vertical-align: top;
!!    text-align: left;
!!    padding-right: 20px;
!! }
!! table.regex td.index, table.regex th.index {
!!    text-align: right;
!! }
!! </style>)";
	m_humdrum_text << style << endl;


}



//////////////////////////////
//
// Tool_autocadence::markupScore --
//

void Tool_autocadence::markupScore(HumdrumFile& infile) {
	for (int i=0; i<(int)m_matches.size(); i++) {
		addMatchToScore(infile, i);
	}
}



//////////////////////////////
//
// Tool_autocadence::addMatchToScore --
//

void Tool_autocadence::addMatchToScore(HumdrumFile& infile, int matchIndex) {
	vector<int>& coord = m_matches.at(matchIndex);
	int vindex = coord.at(0);
	int pindex = coord.at(1);
	int nindex = coord.at(2);
	auto& info = m_sequences.at(vindex).at(pindex).at(nindex);
	// get<0> is the sequence string.
	HTp startL = std::get<1>(info);  // starting token of cadence formula, lower voice
	HTp startU = std::get<2>(info);  // starting token of cadence formula, upper voice

	if (startL == NULL) {
		cerr << "WARNING: startL is NULL" << endl;
		return;
	}
	if (startU == NULL) {
		cerr << "WARNING: startU is NULL" << endl;
		return;
	}

	int lindex = startL->getLineIndex();
	vector<int>& dindexes = std::get<3>(info);
	if (dindexes.empty()) {
		cerr << "WARNING: dindexes is empty" << endl;
		return;
	}
	// Ignoring any secondary matches for same sequence for now:
	int dindex = dindexes.at(0);
	Tool_autocadence::CadenceDefinition& definition = m_definitions.at(dindex);
	string& funcL = definition.m_funcL; // CVF of lower voice
	string& funcU = definition.m_funcU; // CVF of upper voice
	// string& name  = definition.m_name;  // name of cadence formula
	string& regex = definition.m_regex; // regular expression defining formula
	int count = getRegexSliceCount(regex);
	HTp endL = NULL;  // ending token of cadence formula, lower voice
	HTp endU = NULL;  // ending token of cadence formula, upper voice
	int status = getCadenceEndSliceNotes(endL, endU, count, infile, lindex, vindex, pindex);
	if (!status) {
		cerr << "Problem extracting slide end for cadence" << endl;
		return;
	}

	// No cadence formula across a section boundary.
	int firstLine = std::min(lindex, startU->getLineIndex());
	int lastLine  = std::max(endL->getLineIndex(), endU->getLineIndex());
	if (hasSectionBreakBetween(infile, firstLine, lastLine)) {
		return;
	}

	// cerr << "ENDING LOWER: " << endL << "\tENDING UPPER: " << endU << endl;

	// Add CVF to last note of cadence formulas:
	string valueL = endL->getValue("auto", "cvf");
	if (valueL.empty()) {
		valueL = funcL;
	} else {
		valueL += ",";
		valueL += funcL;
	}
	if (m_showFormulaIndexQ) {
		valueL += to_string(dindex);
	}
	// Indicate voice indexes of two voices involved in CVF pair:
	// valueL += "V" + to_string(vindex);
	// valueL += "P" + to_string(pindex);
	endL->setValue("auto", "cvf", valueL);

	string valueU = endU->getValue("auto", "cvf");
	if (valueU.empty()) {
		valueU = funcU;
	} else {
		valueU += ",";
		valueU += funcU;
	}
	if (m_showFormulaIndexQ) {
		valueU += to_string(dindex);
	}
	endU->setValue("auto", "cvf", valueU);

	bool altizansL   = (funcL == "A") || (funcL == "a");
	bool altizansU   = (funcU == "A") || (funcU == "a");
	bool tenorizansL = (funcL == "T") || (funcL == "t") || (funcL == "z");
	bool tenorizansU = (funcU == "T") || (funcU == "t") || (funcU == "z");
	if (altizansL || altizansU) {
		// Altizans present: Phrygian only via initial +6/-6; skip tenorizans test.
		int semis = getSignedSemitoneHarmonic(startL, startU);
		if ((semis == 6) || (semis == -6)) {
			if (altizansL) {
				endL->setValue("auto", "phrygian", "true");
			}
			if (altizansU) {
				endU->setValue("auto", "phrygian", "true");
			}
		}
	} else if (tenorizansL || tenorizansU) {
		int semis = getSignedSemitoneHarmonic(startL, startU);
		if ((semis == 11) || (semis == 1) || (semis == -1) || (semis == -11)) {
			if (tenorizansL) {
				endL->setValue("auto", "phrygian", "true");
			}
			if (tenorizansU) {
				endU->setValue("auto", "phrygian", "true");
			}
		}
	}

	if (m_colorQ) {
		colorNotes(startL, endL);
		colorNotes(startU, endU);
	}

}



//////////////////////////////
//
// Tool_autocadence::colorNotes -- Color notes inclusive between two notes.
//

void Tool_autocadence::colorNotes(HTp startTok, HTp endTok) {
	if (startTok == NULL) {
		cerr << "Warning: startTok is null" << endl;
	}
	if (endTok == NULL) {
		cerr << "Warning: endTok is null" << endl;
	}
	int startTrack = startTok->getTrack();
	int endTrack = startTok->getTrack();
	if (startTrack != endTrack) {
		cerr << "Start and ending tracks are not the same: " << startTrack << " and " << endTrack << endl;
		return;
	}
	// cerr << "\n\tcolor notes startLine = " << startTok->getLineIndex() << endl;
	// cerr << "\tcolor notes endLine   = " << endTok->getLineIndex() << endl;
	HTp current = startTok;
	while (current) {
		if (!current->isData()) {
			current = current->getNextToken();
			continue;
		}
		if (current->isNull()) {
			current = current->getNextToken();
			continue;
		}
		//	if (current->isRest()) {
		//		current = current->getNextToken();
		//		continue;
		//	}
		string text = *current;
		text += m_marker;
		current->setText(text);
	
		if (current == endTok) {
			break;
		}

		current = current->getNextToken();
	}

	if (m_nobackQ && (startTok->isNullToken() || startTok->isSustainedNote())) {
		highlightNoteAttack(startTok);
	}
}



//////////////////////////////
//
// Tool_autocadence::highlightNoteAttack -- search backards from a sustain
//    to highlight start of note.
//

void Tool_autocadence::highlightNoteAttack(HTp startTok) {
	bool markedQ = true;
	if (startTok->isNullToken()) {
		HTp resolved = startTok->resolveNullToken();
		if (!resolved) {
			return;
		}
		if (resolved->isRest()) {
			// maybe color?
			return;
		}
		if (resolved->isNoteAttack()) {
			string text = resolved->getText();
			text += m_marker;
			resolved->setText(text);
			return;
		} else {
			startTok = resolved;
			string text = resolved->getText();
			text += m_marker;
			resolved->setText(text);
			markedQ = true;
		}
	}
	if (startTok->isRest()) {
		return;
	}
	int b40 = Convert::kernToBase40(startTok);
	if (!markedQ) {
		string text = startTok->getText();
		text += m_marker;
		startTok->setText(text);
	}
	HTp current = startTok->getPreviousToken();
	while (current) {
		if (!current->isData()) {
			current = current->getPreviousToken();
			continue;
		}
		if (current->isNullToken()) {
			current = current->getPreviousToken();
			continue;
		}
		if (current->isRest()) {
			break;
		}
		int b40t = Convert::kernToBase40(current);
		if (b40t != b40) {
			break;
		}
		string text = current->getText();
		text += m_marker;
		current->setText(text);
		if (current->isNoteAttack()) {
			break;
		}
		current = current->getPreviousToken();
	}
}



//////////////////////////////
//
// Tool_autocadence::getCadenceEndSliceNotes --
//    lindex = starting line of the cadence definition
//    vindex = voice index (nth **kern spine, starting with lowest, indexed by 0
//    pindex = pairing index between two voices
//
// m_intervals: The counterpoint intervals for each pair of notes.
// The data is store in a 3-D vector, where the first dimension is the
// line in the score, the second dimension is the voice (kern spine) index in
// the score for the lower voice.  For example, if the score has four **kern
// spines, the second dimension size will be four, and the third dimensions
// will be 3, 2, 1 and 0.  
// Dimensions:
//     0: line index in the Humdrum data
//     1: voice index of the lower voice
//     2: pairing interval of two voice generating the interval
// Parameters for tuple:
//     0: interval string for the note pair (or empty if no interval.
//     1: the token for the lower voice note
//     2: the token for the upper voice note
// std::vector<std::vector<std::vector<std::tuple<std::string, HTp, HTp>>>> m_intervals;

bool Tool_autocadence::getCadenceEndSliceNotes(HTp& endL, HTp& endU, int count,
		HumdrumFile& infile, int lindex, int vindex, int pindex) {
	endL = NULL;
	endU = NULL;
	int counter = 0;
	int lineIndex = lindex;
	int endIndex = -1;
	while ((counter < count) && (lineIndex < (int)m_intervals.size())) {
		if (!infile[lineIndex].isData()) {
			lineIndex++;
			continue;
		}
		string& interval = std::get<0>(m_intervals.at(lineIndex).at(vindex).at(pindex));
		if (!interval.empty()) {
			counter++;
			if (counter == count) {
				endIndex = lineIndex;
				break;
			}
		}
		lineIndex++;
	}
	if (counter != count) {
		cerr << "ERROR: Could not find full cadence definition in score" << endl;
		return false;
	}

	// find the lower voice token:
	int fieldIndex = -1;
	int kcounter = 0;
	for (int i=0; i<infile[endIndex].getFieldCount(); i++) {
		HTp token = infile.token(endIndex, i);
		if (!token->isKern()) {
			continue;
		}
		int subtrack = token->getSubtrack();
		if (subtrack > 1) {
			// Multiple layers on staff, ignore secondary layers:
			continue;
		}
		if (kcounter == vindex) {
			fieldIndex = i;
			endL = token;
			break;
		} else {
			kcounter++;
		}
	}

	if (endL == NULL) {
		cerr << "ERROR: Problem finding lower voice ending token" << endl;
		return false;
	}

	int pcounter = 0;
	for (int i=fieldIndex+1; i<infile[endIndex].getFieldCount(); i++) {
		HTp token = infile.token(endIndex, i);
		if (!token->isKern()) {
			continue;
		}
		int subtrack = token->getSubtrack();
		if (subtrack > 1) {
			// Multiple layers on staff, ignore secondary layers:
			continue;
		}
		if (pcounter == pindex) {
			endU = token;
			break;
		} else {
			pcounter++;
		}
	}
	
	if (endU == NULL) {
		cerr << "ERROR: Problem finding upper voice ending token" << endl;
		return false;
	}

	return true;
}



//////////////////////////////
//
// Tool_autocadence::getRegexSliceCount --
//      Example: R"(^(?:R_1|7_1|-?\d+_-?[^1]):1, 7_1:2, 8_1:-3, 6_1:1, 6_-2:2, 8_)"
//      Count the number of commas and add 1.
//      Maybe need to be careful with look behinds, but probably ok.
//

int Tool_autocadence::getRegexSliceCount(const string& regex) {
	int count = (int)std::count(regex.begin(), regex.end(), ',');
	return count + 1;

}



//////////////////////////////
//
// Tool_autocadence::printMatchCount -- Print number of cadence formula
//      match counts for score.  If there are duplicate matches for any
//      sequence (more than one cadence formula matches a single sequence),
//      then these secondary matches are give after the main number of
//      matches in parentheses.
//

void Tool_autocadence::printMatchCount(void) {
	int count = (int)m_matches.size();
	int subcount = 0;
	for (int i=0; i<(int)m_matches.size(); i++) {
		auto& info = m_sequences.at(m_matches[i][0]).at(m_matches[i][1]).at(m_matches[i][2]);
		vector<int>& matches = std::get<3>(info);
		subcount += (int)matches.size() - 1;
	}

	m_humdrum_text << count;
	if (subcount > 0) {
		m_humdrum_text << "(" << subcount << ")";
	}
	m_humdrum_text << endl;
}



//////////////////////////////
//
// Tool_autocadence::printCadenceTable -- Print cadence-label counts
//      (summed over all input files when reading a file set/stream) as a
//      Humdrum table (**count, **cadence), sorted by count descending.
//      Only labels that occur at least once are listed.
//

void Tool_autocadence::printCadenceTable(void) {
	vector<pair<string, int>> rows(m_cadenceTypeCounts.begin(),
			m_cadenceTypeCounts.end());
	sort(rows.begin(), rows.end(),
			[](const pair<string, int>& a, const pair<string, int>& b) {
				if (a.second != b.second) {
					return a.second > b.second;
				}
				return a.first < b.first;
			});

	m_humdrum_text.str("");
	m_humdrum_text << "**count\t**cadence" << endl;
	// *cdata tells kernify (run by verovio on staffless input) to render
	// these spines as text (**cdata-*) instead of hiding them (**xcdata-*).
	m_humdrum_text << "*cdata\t*cdata" << endl;
	for (int i=0; i<(int)rows.size(); i++) {
		m_humdrum_text << rows[i].second << "\t" << rows[i].first << endl;
	}
	m_humdrum_text << "*-\t*-" << endl;
}



//////////////////////////////
//
// Tool_autocadence::searchIntervalSequences --
//
//
// m_sequences dimensions:
// 	0: voice index
// 	1: voice pair index
//    2: an array of tuples containing sequences
// Parameters for tuple:
// 	0: sequence to search
// 	1: first note of sequence in score (lower voice)
// 	2: first note of sequence in score (upper voice)
//    3: vector of ints: int is the m_definitions cadence index
//

void Tool_autocadence::searchIntervalSequences(void) {
	m_matches.clear();
	for (int i=0; i<(int)m_sequences.size(); i++) {
		for (int j=0; j<(int)m_sequences[i].size(); j++) {
			for (int k=0; k<(int)m_sequences[i][j].size(); k++) {
				string& feature = std::get<0>(m_sequences.at(i).at(j).at(k));
				for (int m=0; m<(int)m_definitions.size(); m++) {
					CadenceDefinition& def = m_definitions.at(m);
					std::regex_constants::match_flag_type flags = std::regex_constants::match_default;
					if (!def.m_regex.empty() && (def.m_regex[0] == '^')) {
						flags = std::regex_constants::match_continuous;
					}
					if (regex_search(feature, def.m_compiled, flags)) {
						vector<int>& matches = std::get<3>(m_sequences.at(i).at(j).at(k));
						// cerr << "FOUND MATCH: " << m << endl;
						matches.push_back(m);
						m_matches.emplace_back(vector<int>{i, j, k});
						break;
					}
				}
			}
		}
	} 
}



//////////////////////////////
//
// Tool_autocadence::prepareDefinitionList -- Extract a list of definition indexes
//    for use with PREHTML table.  Could count number of times definition was
//    used in score.
//

void Tool_autocadence::prepareDefinitionList(set<int>& list) {
	list.clear();

	for (int i=0; i<(int)m_matches.size(); i++) {
		int& vindex = m_matches.at(i).at(0);
		int& pindex = m_matches.at(i).at(1);
		int& nindex = m_matches.at(i).at(2);
		auto& info  = m_sequences.at(vindex).at(pindex).at(nindex);
		vector<int>& matches = std::get<3>(info);
		for (int m=0; m<(int)matches.size(); m++) {
			int dindex = matches.at(m);
			list.insert(dindex);
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::printSequenceMatches -- Print only sequences that are matches to cadence formulas.
// 	The first column indicate which formula index (empty if none).
//
// std::vector< // voice index
// 	std::vector< // voice pair index
// 		std::vector< // list of sequences
// 			std::tuple<std::string, HTp, HTp, std::vector<int>>
// 		>
// 	>
// > m_sequences;
//
// Dimensions of m_sequences:
//    0: voice index
//    1: voice pair index
//    2: an array of tuples containing sequences
// Parameters for tuple:
//    0: sequence to search
//    1: first note of sequence in score (lower voice)
//    2: first note of sequence in score (upper voice)
//    3: vector of ints: int is the m_definitions cadence index
// std::vector<std::vector<int>> m_matches;

void Tool_autocadence::printSequenceMatches(void) {
	for (int i=0; i<(int)m_matches.size(); i++) {
		int& vindex = m_matches.at(i).at(0);
		int& pindex = m_matches.at(i).at(1);
		int& nindex = m_matches.at(i).at(2);
		auto& info = m_sequences.at(vindex).at(pindex).at(nindex);
		vector<int>& matches = std::get<3>(info);
		if (matches.empty()) {
			continue;
		}


		for (int m=0; m<(int)matches.size(); m++) {
			int dindex = matches.at(m);
			auto& cinfo = m_definitions.at(dindex);
			string& name = cinfo.m_name;
			m_humdrum_text << name;
			if (m<(int)matches.size() - 1) {
				m_humdrum_text << ",";
			}
		}

		m_humdrum_text << "\t";

		for (int m=0; m<(int)matches.size(); m++) {
			m_humdrum_text << matches[m];
			if (m<(int)matches.size() - 1) {
				m_humdrum_text << ",";
			}
		}

		m_humdrum_text << "\t";
		string& sequence = std::get<0>(info);
		m_humdrum_text << sequence << endl;
	}
}


// Version that prints directly from m_sequences:

void Tool_autocadence::printSequenceMatches2(void) {
	for (int i=0; i<(int)m_sequences.size(); i++) {
		for (int j=0; j<(int)m_sequences.at(i).size(); j++) {
			if (!(i==0 && j==0)) {
				m_humdrum_text << endl;
			}
			m_humdrum_text << "# Matches for voices " << (i+1) << " TO " << (i+1+j+1) << endl;
			for (int k=0; k<(int)m_sequences.at(i).at(j).size(); k++) {
				string& sequence = std::get<0>(m_sequences.at(i).at(j).at(k));
				vector<int>& matches = std::get<3>(m_sequences.at(i).at(j).at(k));
				if (matches.empty()) {
					continue;
				}
				for (int m=0; m<(int)matches.size(); m++) {
					m_humdrum_text << matches[m];
					if (m<(int)matches.size() - 1) {
						m_humdrum_text << ",";
					}
				}
				m_humdrum_text << "\t";
				for (int m=0; m<(int)matches.size(); m++) {
					auto& cinfo = m_definitions.at(matches[m]);
					string& name = cinfo.m_name;
					m_humdrum_text << name;
					if (m<(int)matches.size() - 1) {
						m_humdrum_text << ",";
					}
				}
				m_humdrum_text << "\t";
				m_humdrum_text << sequence << endl;
			}
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::printSequenceInfo --
//
// std::vector<std::vector<std::vector<std::tuple<std::string, HTp, HTp, std::vector<int>>>>> m_sequences;
// Dimensions of m_sequences:
//    0: voice index
//    1: voice pair index
//    2: an array of tuples containing sequences
// Parameters for tuple:
//    0: sequence to search
//    1: first note of sequence in score (lower voice)
//    2: first note of sequence in score (upper voice)
//    3: vector of ints: int is the m_definitions cadence index

void Tool_autocadence::printSequenceInfo(void) {
	for (int i=0; i<(int)m_sequences.size(); i++) {
		for (int j=0; j<(int)m_sequences[i].size(); j++) {
			m_humdrum_text << endl;
			m_humdrum_text << "# Sequences for voices " << (i+1) << " TO " << (i+1+j+1) << endl;
			for (int k=0; k<(int)m_sequences[i][j].size(); k++) {
				string& sequence = std::get<0>(m_sequences[i][j][k]);
				m_humdrum_text << sequence << endl;
			}
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::prepareIntervalSequences --
// Dimensions of m_seqences:
// 	0: voice index of the lower voice
// 	1: voice pair index for upper voice
// Parameters for tuple:
// 	0: sequence to search
// 	1: first note of sequence in score (lower voice)
// 	2: first note of sequence in score (upper voice)
//    3: vector of ints: int is the m_definitions cadence index
//

void Tool_autocadence::prepareIntervalSequences(HumdrumFile& infile) {
	vector<HTp> kstarts;
	infile.getKernSpineStartList(kstarts);
	int ksize = (int)kstarts.size();

	// Allocate space for m_sequence data:
	m_sequences.clear();
	m_sequences.resize(ksize);
	for (int i=0; i<ksize; i++) {
		m_sequences[i].resize(ksize-1-i);
		for (int j=0; j<(int)m_sequences[i].size(); j++) {
			prepareSinglePairSequences(infile, i, j);
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::prepareSinglePairSequences -- Given a voice index and a pairing index, generate
//     sequences of intervals based with the length determined by m_sequenceLength.
//
// Dimensions of m_intervals:
//     0: line index in the Humdrum data
//     1: voice index of the lower voice
//     2: pairing index for two voices
// Parameters for tuple:
//     0: interval string for the note pair (or empty if no interval).
//     1: the token for the lower voice note
//     2: the token for the upper voice note
//
// Dimensions of m_sequences:
//    0: voice index
//    1: voice pair index
//    2: an array of tuples containing sequences
// Parameters for tuple:
//    0: sequence to search
//    1: first note of sequence in score (lower voice)
//    2: first note of sequence in score (upper voice)
//    3: vector of ints: int is the m_definitions cadence index that matches.
//

void Tool_autocadence::prepareSinglePairSequences(HumdrumFile& infile, int vindex, int pindex) {
	for (int i=0; i<infile.getLineCount(); i++) {
		if (!infile[i].isData()) {
			continue;
		}
		string interval = std::get<0>(m_intervals.at(i).at(vindex).at(pindex));
		if (interval.empty()) {
			continue;
		}
		HTp lower = std::get<1>(m_intervals.at(i).at(vindex).at(pindex));
		HTp upper = std::get<2>(m_intervals.at(i).at(vindex).at(pindex));
		// Cadence formulas now start at the suspension itself.  Require a
		// patient/agent pair (s/S against g/G), or a suspension without
		// agent (m/M) against any other sounding voice.
		if (!isCadentialSuspensionPair(lower, upper)) {
			continue;
		}
		string sequence = generateSequenceString(infile, i, vindex, pindex);
// cerr << "ADDING SEQUENCE: " << sequence << endl;
		m_sequences.at(vindex).at(pindex).emplace_back(sequence, lower, upper, vector<int>{});
	}
}



//////////////////////////////
//
// Tool_autocadence::generateSequenceString -- Combine multiple interval strings from
//      m_intervals for the given note pairing.  If there are not enough notes at the
//      end of a score, the length will be shortened based on the number of remaining
//      intervals that are available.
//
// Dimensions of m_intervals:
//     0: line index in the Humdrum data
//     1: voice index of the lower voice
//     2: pairing index for two voices
// Parameters for tuple:
//     0: interval string for the note pair (or empty if no interval).
//     1: the token for the lower voice note
//     2: the token for the upper voice note

string Tool_autocadence::generateSequenceString(HumdrumFile& infile, int lindex, int vindex, int pindex) {
	vector<string> pieces;
	for (int i=lindex; i<infile.getLineCount(); i++) {
		string interval = std::get<0>(m_intervals.at(i).at(vindex).at(pindex));
		if (interval.empty()) {
			continue;
		}
		pieces.push_back(interval);
		if ((int)pieces.size() >= m_sequenceLength) {
			break;
		}
	}

	string output;
	for (int i=0; i<(int)pieces.size(); i++) {
		output += pieces[i];
		if (i < (int)pieces.size() - 1) {
			output += ", ";
		}
	}
	return output;
}



//////////////////////////////
//
// Tool_autocadence::printExtractedPitchInfo -- Print only the extracted pitch infomation.
//

void Tool_autocadence::printExtractedPitchInfo(HumdrumFile& infile) {
	for (int i=0; i < infile.getLineCount(); i++) {
		if (infile[i].isManipulator()) {
			HTp token = infile.token(i, 0);

			if (token->isExInterp()) {
				m_humdrum_text << "**low";
			} else if (token->isTerminator()) {
				m_humdrum_text << "*-";
			} else {
				m_humdrum_text << "*";
			}

			if (token->isExInterp()) {
				for (int j=0; j<infile[i].getFieldCount(); j++) {
					HTp tok = infile.token(i, j);
					if (tok->isKern()) {
						m_humdrum_text << "\t" << "**b7";
					}
				}
				m_humdrum_text << endl;
			} else {
				for (int j=0; j<infile[i].getFieldCount(); j++) {
					HTp tok = infile.token(i, j);
					if (tok->isKern()) {
						m_humdrum_text << "\t" << tok;
					}
				}
				m_humdrum_text << endl;

			}
		} else if (infile[i].isData()) {
			m_humdrum_text << m_lowestPitch.at(i);
			for (int j=0; j<infile[i].getFieldCount(); j++) {
				HTp tok = infile.token(i, j);
				if (!tok->isKern()) {
					continue;
				}
				m_humdrum_text << "\t" << m_pitches.at(i).at(j);
			}
			m_humdrum_text << endl;
		} else if (infile[i].isBarline()) {
			HTp tok = infile.token(i, 0);
			m_humdrum_text << tok;
			for (int j=0; j<infile[i].getFieldCount(); j++) {
				HTp tok2 = infile.token(i, j);
				if (!tok2->isKern()) {
					continue;
				}
				int subtrack = tok2->getSubtrack();
				if (subtrack > 1) {
					continue;
				}
				m_humdrum_text << "\t" << tok;
			}
			m_humdrum_text << endl;
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::printExtractedIntervalInfo -- Print only the extracted interval infomation.
//

void Tool_autocadence::printExtractedIntervalInfo(HumdrumFile& infile) {

	prepareAbbreviations(infile);
	vector<HTp> kspines;
	infile.getKernSpineStartList(kspines);
	int kcount = (int)kspines.size();

	for (int i=0; i < infile.getLineCount(); i++) {

		if (infile[i].isManipulator()) {
			printIntervalManipulatorLine(infile, i, kcount);
		} else if (infile[i].isData()) {
			printIntervalDataLine(infile, i, kcount);
		} else if (infile[i].isBarline()) {
			string bartok = *infile.token(i, 0);
			printIntervalLine(infile, i, kcount, bartok);
		} else if (infile[i].isCommentLocal()) {
			printIntervalLine(infile, i, kcount, "!");
		} else if (infile[i].isInterpretation()) {
			printIntervalLine(infile, i, kcount, "*");
		} else {
			// m_humdrum_text << "!!YY!!" << infile[i] << endl;
		}

		if (!infile[i].hasSpines()) {
			m_humdrum_text << infile[i] << endl;
		} else if (infile[i].isEmpty()) {
			m_humdrum_text << endl;
		}
	}

}



//////////////////////////////
//
// Tool_autocadence::printIntervalManipulatorLine --
//

void Tool_autocadence::printIntervalManipulatorLine(HumdrumFile& infile, int index, int kcount) {
	stringstream line;
	int fcount = infile[index].getFieldCount();
	for (int i=0; i<fcount; i++) {
		HTp token = infile.token(index, i);
		if (i != 0) {
			line << "\t";
		}
		line << token;
		if (!token->isKern()) {
			continue;
		}
		int track = token->getTrack();
		int ntrack = 0;
		if (i < fcount - 1) {
			ntrack = infile.token(index, i+1)->getTrack();
		}
		if (track == ntrack) {
			continue;
		}
		if (kcount > 0) {
			int vindex = m_trackToVoiceIndex.at(track);
			int tcount = kcount - vindex - 1;
			for (int j=0; j<tcount; j++) {
				string value;
				if (token->isExInterp()) {
					value = "**adata";
					if (!m_abbr.at(vindex+1+j).empty()) {
						value += "-";
						value += m_abbr.at(vindex+1+j);
					}
				} else if (token-> isTerminator()) {
					value = "*-";
				} else {
					value = "*";
				}
				line << "\t" << value;
			}
		}
	}
	m_humdrum_text << line.str() << endl;
}



//////////////////////////////
//
// Tool_autocadence::printIntervalDataLine --
//

void Tool_autocadence::printIntervalDataLine(HumdrumFile& infile, int index, int kcount) {
	stringstream line;
	int fcount = infile[index].getFieldCount();
	for (int i=0; i<fcount; i++) {
		HTp token = infile.token(index, i);
		if (i != 0) {
			line << "\t";
		}
		line << token;
		if (!token->isKern()) {
			continue;
		}
		int track = token->getTrack();
		int ntrack = 0;
		if (i < fcount - 1) {
			ntrack = infile.token(index, i+1)->getTrack();
		}
		if (track == ntrack) {
			continue;
		}

		if (kcount > 0) {
			int vindex = m_trackToVoiceIndex.at(track);
			int tcount = kcount - vindex - 1;
			for (int j=0; j<tcount; j++) {
				string value = std::get<0>(m_intervals.at(index).at(vindex).at(j));
				if (value == "") {
					value = ".";
				}
				line << "\t" << value;
			}
		}
	}
	m_humdrum_text << line.str() << endl;
}



//////////////////////////////
//
// Tool_autocadence::printIntervalDataLineScore -- Data line printing for score, adding
//     markers for CFV if present.
//

void Tool_autocadence::printIntervalDataLineScore(HumdrumFile& infile,
		int index, int kcount) {

	vector<string> labels(infile[index].getFieldCount());
	bool foundLabelQ = false;

	vector<string> dissonances(infile[index].getFieldCount());
	bool foundDissonanceQ = false; // just for suspensions

	int fcount = infile[index].getFieldCount();

	stringstream dataline;
	for (int i=0; i<fcount; i++) {
		HTp token = infile.token(index, i);
		if (i != 0) {
			dataline << "\t";
		}
		dataline << token;
		if (!token->isKern()) {
			continue;
		}
		string label = token->getValue("auto", "cvf");
		if (!label.empty()) {
			labels.at(i) = label;
			foundLabelQ = true;
		}
		string dissonance = token->getValue("auto", "dissonance");
		if ((dissonance == "s") || (dissonance == "S") || (dissonance == "g") || (dissonance == "G")) {
			if (!dissonance.empty()) {
				dissonances.at(i) = dissonance;
				foundDissonanceQ = true;
			}
		}
		int track = token->getTrack();
		int ntrack = 0;
		if (i < fcount - 1) {
			ntrack = infile.token(index, i+1)->getTrack();
		}
		if (track == ntrack) {
			continue;
		}
		if (kcount > 0) {
			int vindex = m_trackToVoiceIndex.at(track);
			int tcount = kcount - vindex - 1;
			for (int j=0; j<tcount; j++) {
				string value = std::get<0>(m_intervals.at(index).at(vindex).at(j));
				if (value == "") {
					value = ".";
				}
				dataline << "\t" << value;
			}
		}

	}

	stringstream labelline;
	stringstream cadenceline;
	string clabel;
	if (foundLabelQ) {
		for (int i=0; i<fcount; i++) {
			HTp token = infile.token(index, i);
			int track = token->getTrack();
			int vindex = m_trackToVoiceIndex.at(track);
			if (i != 0) {
				labelline << "\t";
			}
			string label = labels.at(i);
			if (label.empty()) {
				labelline << "!";
			} else {
				labelline << "!LO:TX:a:B:cvf";
				labelline << ":color=" << m_color;
				labelline << ":t=" << label;
				// Full multi-label annotations stay on the note; the cadence
				// combo only uses each voice's first CVF letter.
				string firstLabel = label;
				size_t comma = label.find(',');
				if (comma != string::npos) {
					firstLabel = label.substr(0, comma);
				}
				if (clabel.empty()) {
					clabel += firstLabel;
				} else {
					clabel += "," + firstLabel;
				}
				if (m_popupQ) {
				 	string fname = getFunctionNames(label);
				 	if (!fname.empty()) {
				 		labelline << ":pop=" << fname;
				 	}
				}
			}
			if ((kcount > 0) && (vindex >= 0))  {
				int tcount = kcount - vindex - 1;
				for (int j=0; j<tcount; j++) {
					labelline << "\t!";
				}
			}
		}
	}
	// Cadenze Semplici (every hard criterion passes) are labeled "Authentic"
	// with a strength, overriding any CVF-based label and not requiring a CVF
	// match.  A CVF-table "Authentic" has no strength attached.
	bool sempliciQ = (m_authenticLabels != 0) &&
			meetsCadenzeSempliciCriteria(infile, index);
	// A Plagal arrival on a "9-8-5" or "Phrygian 9-8-5" cadence is merged
	// into that label ("Plagal 9-8-5", "Plagal Phrygian 9-8-5") rather than
	// written as a separate label.
	bool plagalQ = isPlagalArrival(index);
	bool plagalMergedQ = false;
	if (!clabel.empty()) {
		string slabel = sortUniqueChars(clabel);
		string cadence = sempliciQ ? "Authentic" : getCadenceLabel(slabel);
		// Empty string = suppressor entry in m_cadenceLabels: no cadence annotation.
		if (!cadence.empty()) {
			string infolabel = cadence;
			// A bassizans (B or b) at the arrival rules out a Phrygian label.
			bool bassizansQ = (slabel.find_first_of("Bb") != string::npos);
			bool isPhrygian = !bassizansQ && getPhrygian(infile, index);
			if (isPhrygian) {
				if (infolabel.compare(0, 7, "Evaded ") == 0) {
					infolabel.insert(7, "Phrygian ");
				} else if (infolabel.compare(0, 10, "Abandoned ") == 0) {
					infolabel.insert(10, "Phrygian ");
				} else {
					infolabel = "Phrygian " + infolabel;
				}
			}
			if (plagalQ && !sempliciQ &&
					((infolabel == "9-8-5") || (infolabel == "Phrygian 9-8-5"))) {
				infolabel = "Plagal " + infolabel;
				plagalMergedQ = true;
			}
			if (sempliciQ) {
				double strength = getCadenzeSempliciStrength(infile, index, slabel);
				infolabel = writeCadenzeSempliciLine(cadenceline, infolabel, strength);
			} else {
				cadenceline << "!!LO:TX:a:B:rj:color=red:cadence:t=";
				cadenceline << getCadenceDisplayText(infolabel);
			}
			// A hidden (comment-only) Cadenze Semplici returns an empty label and
			// is left out of -t and -i.
			if (m_tableQ && !infolabel.empty()) {
				m_cadenceTypeCounts[infolabel]++;
			}
			if (m_infoQ && !infolabel.empty()) {
				m_info << "cvf=" << slabel << "\tcadence=" << infolabel << "\\nZZZ" << "\tM=" << m_barnum.at(index) << "\tfile=" << infile.getFilename() << endl;
			}
		}
	} else if (sempliciQ) {
		double strength = getCadenzeSempliciStrength(infile, index, "");
		string infolabel = writeCadenzeSempliciLine(cadenceline, "Authentic", strength);
		if (m_tableQ && !infolabel.empty()) {
			m_cadenceTypeCounts[infolabel]++;
		}
		if (m_infoQ && !infolabel.empty()) {
			m_info << "cvf=\tcadence=" << infolabel << "\\nZZZ" << "\tM=" << m_barnum.at(index) << "\tfile=" << infile.getFilename() << endl;
		}
	}

	// Otherwise Plagal is written in addition to any other cadence label
	// on the line.
	if (plagalQ && !plagalMergedQ) {
		if (!cadenceline.str().empty()) {
			cadenceline << "\n";
		}
		cadenceline << "!!LO:TX:a:B:rj:color=red:cadence:t=" << getCadenceDisplayText("Plagal");
		if (m_tableQ) {
			m_cadenceTypeCounts["Plagal"]++;
		}
		if (m_infoQ) {
			m_info << "cvf=" << sortUniqueChars(clabel) << "\tcadence=Plagal\\nZZZ" << "\tM=" << m_barnum.at(index) << "\tfile=" << infile.getFilename() << endl;
		}
	}

	stringstream dissonanceline;
	if (m_showSuspensionsQ && foundDissonanceQ) {
		for (int i=0; i<fcount; i++) {
			HTp token = infile.token(index, i);
			int track = token->getTrack();
			int vindex = m_trackToVoiceIndex.at(track);
			if (i != 0) {
				dissonanceline << "\t";
			}
			string dissonance = dissonances.at(i);
			if (dissonance.empty()) {
				dissonanceline << "!";
			} else {
				dissonanceline << "!LO:TX:a:diss";
				dissonanceline << ":color=" << m_suspensionColor;
				dissonanceline << ":t=" << dissonance;
				if (m_popupQ) {
				 	string dname = getDissonanceNames(dissonance);
				 	if (!dname.empty()) {
				 		dissonanceline << ":pop=" << dname;
				 	}
				}
			}
			if ((kcount > 0) && (vindex >= 0))  {
				int tcount = kcount - vindex - 1;
				for (int j=0; j<tcount; j++) {
					dissonanceline << "\t!";
				}
			}
		}
	}

	stringstream lastmelline;
	int lastcount = 0;
	if (m_lastQ) {
		for (int i=0; i<fcount; i++) {
			if (i != 0) {
				lastmelline << "\t";
			}
			HTp token = infile.token(index, i);
			if (!token->isKern()) {
				lastmelline << "!";
				continue;
			}
			if (token->isNull()) {
				lastmelline << "!";
				continue;
			}
			if (token->isSecondaryTiedNote()) {
				lastmelline << "!";
				continue;
			}
			string interval = token->getValue("auto", "lastmel");
			if (interval.empty()) {
				lastmelline << "!";
				continue;
			} else {
				lastcount++;
				lastmelline << "!LO:TX:b:lastmel:cj:vgrp=7";
				if ((interval == "17" || interval == "P4") ||
				   (interval == "-23" || interval == "-P5")) {
					lastmelline << ":B";
					lastmelline << ":color=" << m_lastMelColor;
				} else {
					lastmelline << ":color=gray";
				}
				lastmelline << ":t=" << interval;
			}
		}
	}

	if (!cadenceline.str().empty()) {
		if (m_triadQ) {
			// do nothing: is global comment
		}
		m_humdrum_text << cadenceline.str() << endl;
	}
	if (!dissonanceline.str().empty()) {
		if (m_triadQ) {
			m_humdrum_text << "!\t";
		}
		m_humdrum_text << dissonanceline.str() << endl;
	}
	if (!labelline.str().empty()) {
		if (m_triadQ) {
			m_humdrum_text << "!\t";
		}
		m_humdrum_text << labelline.str() << endl;
	}
	if (lastcount > 0) {
		if (m_triadQ) {
			m_humdrum_text << "!\t";
		}
		m_humdrum_text << lastmelline.str() << endl;
	}

	if (!dataline.str().empty()) {
		if (m_triadQ) {
			string token = getTriadData(infile, index);
			m_humdrum_text << token << "\t";
		}
		m_humdrum_text << dataline.str() << endl;
	}
}


//////////////////////////////
//
// Tool_autocadence::getCadenceDisplayText -- Cadence label as typeset in
//     the score: one word per line (spaces become "\\n"), with a final
//     "\\n", such as "Evaded\\nClausula\\nVera\\n" or "Plagal\\n".  The
//     final "\\n" lifts the label one line, so every label, including
//     single-word ones, must have it to sit at the same height.
//     -t and -i keep the spaces.
//

string Tool_autocadence::getCadenceDisplayText(const string& label) {
	string output = label;
	HumRegex hre;
	hre.replaceDestructive(output, "\\n", " ", "g");
	output += "\\n";
	return output;
}



//////////////////////////////
//
// Tool_autocadence::getCadenceLabel -- Look up the CVF combination label.
//     Cadenze Semplici are checked separately by the caller, since they
//     override the CVF label.
//     Returns "UNKNOWN" for CVF combos absent from m_cadenceLabels.
//     Returns an empty string for suppressor entries (explicit "" values),
//     which means no cadence annotation should be written.
//

string Tool_autocadence::getCadenceLabel(const string& cvflabel) {
	auto it = m_cadenceLabels.find(cvflabel);
	if (it == m_cadenceLabels.end()) {
		return "UNKNOWN";
	}
	return it->second;
}



//////////////////////////////
//
// Tool_autocadence::prepareCadenzeSempliciAnalyses -- Run supporting analyses used
//     by Cadenze Semplici.  Add new strand preparations here as they are introduced.
//

void Tool_autocadence::prepareCadenzeSempliciAnalyses(HumdrumFile& infile) {
	prepareClosingCounts(infile);
	prepareExtremisBass(infile);
	prepareAverageNoteDuration(infile);
	prepareMensurationChanges(infile);
	preparePlineAttacks(infile);
	prepareMetricPositions(infile);
}



//////////////////////////////
//
// Tool_autocadence::prepareMetricPositions -- Metric position of every line
//     from Tool_metpos (1 for the start of a measure, larger numbers for
//     weaker positions, 0 for none).
//

void Tool_autocadence::prepareMetricPositions(HumdrumFile& infile) {
	Tool_metpos metpos;
	vector<string> argv;
	argv.push_back("metpos");
	metpos.process(argv);
	metpos.getMetricPositions(infile, m_metricPositions);
}



//////////////////////////////
//
// Tool_autocadence::preparePlineAttacks -- Mark the data lines where a voice
//     starts a poetic line (a *pline observation).  *pline tokens already in
//     the **kern spines of the input are used when present; otherwise the
//     poetic lines are computed with Tool_pliner.
//

void Tool_autocadence::preparePlineAttacks(HumdrumFile& infile) {
	m_plineAttacks.clear();
	m_plineAttacks.resize(infile.getLineCount());
	int trackCount = infile.getTrackCount();
	for (int i=0; i<infile.getLineCount(); i++) {
		if (infile[i].isData()) {
			m_plineAttacks[i].resize(trackCount + 1, false);
		}
	}

	// Existing *pline tokens apply to the next data token in their spine.
	bool found = false;
	for (int i=0; i<infile.getLineCount(); i++) {
		if (!infile[i].isInterpretation()) {
			continue;
		}
		for (int j=0; j<infile[i].getFieldCount(); j++) {
			HTp token = infile.token(i, j);
			if (!token->isKern()) {
				continue;
			}
			if (token->compare(0, 7, "*pline:") != 0) {
				continue;
			}
			HTp next = token->getNextToken();
			while (next && !next->isData()) {
				next = next->getNextToken();
			}
			if (!next) {
				continue;
			}
			m_plineAttacks.at(next->getLineIndex()).at(token->getTrack()) = true;
			found = true;
		}
	}
	if (found) {
		return;
	}

	Tool_pliner pliner;
	vector<string> argv;
	argv.push_back("pliner");
	pliner.process(argv);
	map<int, map<int, string>> plines;
	pliner.getPlines(infile, plines);
	for (auto& lineEntry : plines) {
		int line = lineEntry.first;
		if ((line < 0) || (line >= (int)m_plineAttacks.size())) {
			continue;
		}
		if (m_plineAttacks[line].empty()) {
			continue;
		}
		for (auto& trackEntry : lineEntry.second) {
			int track = trackEntry.first;
			if ((track > 0) && (track <= trackCount)) {
				m_plineAttacks[line][track] = true;
			}
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::prepareMensurationChanges -- Mark the interpretation
//     lines where any **kern spine changes its time signature (*M), its
//     mensuration sign (*met), or its original mensuration sign (*omet).
//     The first value in each spine is not a change, nor is a restatement
//     of the value that is already active.
//

void Tool_autocadence::prepareMensurationChanges(HumdrumFile& infile) {
	m_mensurationChanges.clear();
	m_mensurationChanges.resize(infile.getLineCount(), false);

	// Active *M, *met and *omet values for each track.
	vector<vector<string>> active(infile.getTrackCount() + 1, vector<string>(3));

	for (int i=0; i<infile.getLineCount(); i++) {
		if (!infile[i].isInterpretation()) {
			continue;
		}
		for (int j=0; j<infile[i].getFieldCount(); j++) {
			HTp token = infile.token(i, j);
			if (!token->isKern()) {
				continue;
			}
			int kind = -1;
			if (token->isTimeSignature()) {
				kind = 0;
			} else if (token->isMensurationSymbol()) {
				kind = 1;
			} else if (token->isOriginalMensurationSymbol()) {
				kind = 2;
			}
			if (kind < 0) {
				continue;
			}
			string& previous = active.at(token->getTrack()).at(kind);
			if ((!previous.empty()) && (previous != *token)) {
				m_mensurationChanges[i] = true;
			}
			previous = *token;
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::prepareAverageNoteDuration -- Mean tied duration of
//     every note attack in the piece (rests, grace notes, null tokens and
//     tie continuations are ignored).
//

void Tool_autocadence::prepareAverageNoteDuration(HumdrumFile& infile) {
	m_averageNoteDuration = 0.0;
	double sum = 0.0;
	int count = 0;
	for (int i=0; i<infile.getLineCount(); i++) {
		if (!infile[i].isData()) {
			continue;
		}
		for (int j=0; j<infile[i].getFieldCount(); j++) {
			HTp token = infile.token(i, j);
			if (!token->isKern()) {
				continue;
			}
			if (token->isNull() || token->isRest() || token->isGrace() ||
					token->isSecondaryTiedNote()) {
				continue;
			}
			sum += token->getTiedDuration().getFloat();
			count++;
		}
	}
	if (count > 0) {
		m_averageNoteDuration = sum / count;
	}
}



//////////////////////////////
//
// Tool_autocadence::prepareClosingCounts -- Count closing voices at each
//     observation point, using the same metric as Tool_closing.  The closing
//     tool itself is left unchanged; only its analysis API is reused here.
//

void Tool_autocadence::prepareClosingCounts(HumdrumFile& infile) {
	m_closingCounts.clear();
	m_closingCounts.resize(infile.getLineCount(), -1);

	// A staff with more than one layer can have several closing events on the
	// same line, but it is a single voice, so count each track only once.
	vector<bool> counted(infile.getTrackCount() + 1, false);

	for (int i=0; i<infile.getLineCount(); i++) {
		if (!infile[i].isData()) {
			continue;
		}
		fill(counted.begin(), counted.end(), false);
		int sum = 0;
		for (int j=0; j<infile[i].getFieldCount(); j++) {
			HTp token = infile.token(i, j);
			if (!infile.isClosingEvent(token)) {
				continue;
			}
			int track = token->getTrack();
			if (counted[track]) {
				continue;
			}
			counted[track] = true;
			sum++;
		}
		m_closingCounts[i] = sum;
	}
}



//////////////////////////////
//
// Tool_autocadence::meetsCadenzeSempliciCriteria -- Hard criteria: every check
//     here must pass before a moment is labeled as a Cadenze Semplici
//     ("Authentic" with a strength).  How strong the
//     cadence is determined by getCadenzeSempliciStrength().
//

bool Tool_autocadence::meetsCadenzeSempliciCriteria(HumdrumFile& infile, int index) {
	// Hard 1: extremis lowest line approaches by an "incorrect" bassizans
	// (falling fifth or rising fourth), including voice transfers.
	if (!hasIncorrectBassizans(index)) {
		return false;
	}

	// No cadence across a section boundary: the bass note approaching the
	// arrival must be in the same section.
	for (int j=1; j<(int)m_bassEvents.size(); j++) {
		if (m_bassEvents[j].line == index) {
			if (hasSectionBreakBetween(infile, m_bassEvents[j-1].line, index)) {
				return false;
			}
			break;
		}
	}

	// Hard 2: last --root observation before the arrival is an uppercase
	// letter (major triad or major third).  CVF matches are not required.
	if (!hasPreviousMajorSonority(infile, index)) {
		return false;
	}

	// Hard 3: a voice moves from the leading tone up by semitone onto
	// the root of the arrival chord, in that same voice, at the arrival.
	if (!hasLeadingToneToRoot(infile, index)) {
		return false;
	}

	return true;
}



//////////////////////////////
//
// Tool_autocadence::getCadenzeSempliciStrength -- Soft criteria for a moment that
//     already passed meetsCadenzeSempliciCriteria().  Each satisfied criterion
//     scores 1, the total is normalized by the number of criteria to the
//     range 0..1, and rounded to 3 decimal places.  cvflabel is the sorted
//     CVF combination at the arrival (empty when there are no CVF labels).
//     Add further soft criteria as additional checks below.
//

double Tool_autocadence::getCadenzeSempliciStrength(HumdrumFile& infile, int index,
		const string& cvflabel) {
	int score = 0;
	int total = 0;
	auto criterion = [&](bool passed) {
		total++;
		if (passed) {
			score++;
		}
	};
	// A criterion worth up to maximum points.
	auto weightedCriterion = [&](int points, int maximum) {
		total += maximum;
		score += points;
	};

	// Soft 1: a "C" (cantizans) CVF is present at the cadential arrival.
	criterion(cvflabel.find('C') != string::npos);

	// Soft 2: at least one voice closes at the cadential arrival.
	criterion(hasClosingVoicesAtArrival(index));

	// Soft 3: no suspension (s/g/S/G) from the arrival through two minims later.
	criterion(hasNoEnsuingSuspension(infile, index));

	// Soft 4: the highest note of the arrival sonority is not the chord fifth.
	criterion(!hasFifthAsHighestNote(infile, index));

	// Soft 5: the arrival notes are longer than the piece's average note.
	criterion(hasLongArrivalNotes(infile, index));

	// Soft 6: the bassizans leap into the arrival happens in one real voice
	// rather than only in the synthetic lowest line.
	criterion(hasRealVoiceBassizans(infile, index));

	// Soft 7: a mensuration change happens in the arrival's measure or in
	// the measure after it.
	criterion(hasMensurationChange(infile, index));

	// Soft 8: either no voice starts a poetic line at the arrival but at
	// least one voice starts a poetic line on its next attack after the
	// arrival, or the arrival's measure ends in a double bar.
	criterion(hasPlineAfterArrival(infile, index) ||
			hasDoubleBarEnding(infile, index));

	// Soft 9: the metric position of the arrival: 2 points at the start of
	// a measure (metpos 1), 1 point at the next strongest position
	// (metpos 2), and 0 otherwise.
	weightedCriterion(getMetricPositionPoints(index), 2);

	return std::round(1000.0 * score / total) / 1000.0;
}



//////////////////////////////
//
// Tool_autocadence::getCadenzeSempliciStrengthText -- Cadenze Semplici strength printed
//     with up to 3 decimal places and trailing zeros dropped, such as
//     "0.667", "0.3", "1.0" or "0.0".
//

string Tool_autocadence::getCadenzeSempliciStrengthText(double strength) {
	char buffer[32];
	snprintf(buffer, sizeof(buffer), "%.3f", strength);
	string output = buffer;
	output.erase(output.find_last_not_of('0') + 1);
	if (!output.empty() && (output.back() == '.')) {
		output += '0';
	}
	return output;
}



//////////////////////////////
//
// Tool_autocadence::getCadenzeSempliciCategory -- Strength category for -a 1/2:
//     "Strong Authentic" (>= 0.75), "Weak Authentic" (>= 0.45) or
//     "Attenuated Authentic" (< 0.45).
//

string Tool_autocadence::getCadenzeSempliciCategory(double strength) {
	if (strength >= 0.75) {
		return "Strong Authentic";
	} else if (strength >= 0.45) {
		return "Weak Authentic";
	}
	return "Attenuated Authentic";
}



//////////////////////////////
//
// Tool_autocadence::writeCadenzeSempliciLine -- Write the cadence line for a
//     Cadenze Semplici moment.  label is "Authentic", possibly with a prefix
//     such as "Phrygian ".  Modes for -a (--authentic-labels):
//        0: Cadenze Semplici and Plagal analyses skipped (this function
//           is not called)
//        1: text category (Strong/Weak/Attenuated Authentic);
//           Attenuated written as a comment that verovio does not display
//        2: same as 1, with Attenuated displayed
//        3: decimal strength; Attenuated written as a hidden comment
//        4: decimal strength, all displayed
//     Default is mode 1.  Returns the label used for -t counts and -i info:
//     the category in modes 1/2, or "Authentic 0.5" style in modes 3/4.
//     Returns an empty string for a hidden cadence, which -t and -i skip.
//

string Tool_autocadence::writeCadenzeSempliciLine(ostream& out, const string& label,
		double strength) {
	int mode = m_authenticLabels;
	bool textQ = (mode <= 2);
	bool hiddenQ = ((mode == 1) || (mode == 3)) &&
			(getCadenzeSempliciCategory(strength) == "Attenuated Authentic");

	string output = label;
	if (textQ) {
		size_t pos = output.find("Authentic");
		if (pos != string::npos) {
			output.replace(pos, 9, getCadenzeSempliciCategory(strength));
		}
	}
	string strengthText = getCadenzeSempliciStrengthText(strength);

	if (hiddenQ) {
		// Plain global comment: kept in the score but not typeset.
		out << "!!" << output;
		if (!textQ) {
			out << ": " << strengthText;
		}
		return "";
	}
	if (!textQ) {
		output += " " + strengthText;
	}
	out << "!!LO:TX:a:B:rj:color=red:cadence:t=" << getCadenceDisplayText(output);
	return output;
}



//////////////////////////////
//
// Tool_autocadence::hasFifthAsHighestNote -- True when the highest sounding
//     pitch at the arrival (including notes sustained into it) is a perfect
//     fifth above the arrival root.
//

bool Tool_autocadence::hasFifthAsHighestNote(HumdrumFile& infile, int index) {
	int rootPc = arrivalRootPitchClass(infile, index);
	if (rootPc < 0) {
		return false;
	}
	int highest = 0;
	vector<int> midis = infile[index].getMidiPitchesResolveNull();
	for (int midi : midis) {
		int m = midi < 0 ? -midi : midi;
		if (m > highest) {
			highest = m;
		}
	}
	if (highest <= 0) {
		return false;
	}
	return (highest - rootPc + 120) % 12 == 7;
}



//////////////////////////////
//
// Tool_autocadence::hasLongArrivalNotes -- True when the mean tied duration
//     of the notes attacked at the arrival is greater than the average note
//     duration of the whole piece.
//

bool Tool_autocadence::hasLongArrivalNotes(HumdrumFile& infile, int index) {
	if ((index < 0) || (index >= infile.getLineCount())) {
		return false;
	}
	if (!infile[index].isData()) {
		return false;
	}
	double sum = 0.0;
	int count = 0;
	for (int j=0; j<infile[index].getFieldCount(); j++) {
		HTp token = infile.token(index, j);
		if (!token->isKern()) {
			continue;
		}
		if (token->isNull() || token->isRest() || token->isGrace() ||
				token->isSecondaryTiedNote()) {
			continue;
		}
		sum += token->getTiedDuration().getFloat();
		count++;
	}
	if (count == 0) {
		return false;
	}
	return (sum / count) > m_averageNoteDuration;
}



//////////////////////////////
//
// Tool_autocadence::hasMensurationChange -- True when a mensuration change
//     (see prepareMensurationChanges) happens anywhere in the measure that
//     contains the arrival or in the measure after it.
//

bool Tool_autocadence::hasMensurationChange(HumdrumFile& infile, int index) {
	if ((index < 0) || (index >= (int)m_mensurationChanges.size())) {
		return false;
	}

	// Before the arrival: back to the barline that starts its measure.
	for (int i=index-1; i>=0; i--) {
		if (infile[i].isBarline()) {
			break;
		}
		if (m_mensurationChanges[i]) {
			return true;
		}
	}

	// After the arrival: stop at the barline that ends the following measure.
	int barlines = 0;
	for (int i=index+1; i<infile.getLineCount(); i++) {
		if (infile[i].isBarline()) {
			barlines++;
			if (barlines >= 2) {
				break;
			}
		}
		if (m_mensurationChanges[i]) {
			return true;
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::hasPlineAfterArrival -- True when no voice has a *pline
//     observation at the arrival, and at least one voice has a *pline
//     observation on its next note attack after the arrival.  That attack
//     must be in the arrival's measure or in one of the two measures after
//     it.
//

bool Tool_autocadence::hasPlineAfterArrival(HumdrumFile& infile, int index) {
	if ((index < 0) || (index >= (int)m_plineAttacks.size())) {
		return false;
	}
	if (m_plineAttacks[index].empty()) {
		return false;
	}
	for (bool plineQ : m_plineAttacks[index]) {
		if (plineQ) {
			return false;
		}
	}

	// Voices whose next attack after the arrival has already been checked.
	vector<bool> done(infile.getTrackCount() + 1, false);

	// Stop at the barline that ends the second measure after the arrival.
	int barlines = 0;
	for (int i=index+1; i<infile.getLineCount(); i++) {
		if (infile[i].isBarline()) {
			barlines++;
			if (barlines >= 3) {
				break;
			}
			continue;
		}
		if (!infile[i].isData()) {
			continue;
		}
		for (int j=0; j<infile[i].getFieldCount(); j++) {
			HTp token = infile.token(i, j);
			if (!token->isKern()) {
				continue;
			}
			int track = token->getTrack();
			if (done[track]) {
				continue;
			}
			if (token->isNull() || token->isRest() || token->isSecondaryTiedNote()) {
				continue;
			}
			done[track] = true;
			if (m_plineAttacks[i][track]) {
				return true;
			}
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::hasDoubleBarEnding -- True when the barline that ends
//     the arrival's measure is a double bar in any **kern spine: a final
//     barline (==), a double bar (=||), or a repeat sign (such as =:|! or
//     =!|:).
//

bool Tool_autocadence::hasDoubleBarEnding(HumdrumFile& infile, int index) {
	if ((index < 0) || (index >= infile.getLineCount())) {
		return false;
	}
	for (int i=index+1; i<infile.getLineCount(); i++) {
		if (infile[i].isBarline()) {
			return isDoubleBarline(infile, i);
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::isDoubleBarline -- True when a barline line is a double
//     bar in any **kern spine: a final barline (==), a double bar (=||), or
//     a repeat sign (such as =:|! or =!|:).
//

bool Tool_autocadence::isDoubleBarline(HumdrumFile& infile, int index) {
	if (!infile[index].isBarline()) {
		return false;
	}
	for (int j=0; j<infile[index].getFieldCount(); j++) {
		HTp token = infile.token(index, j);
		if (!token->isKern()) {
			continue;
		}
		if ((token->find("==") != string::npos) ||
				(token->find("||") != string::npos) ||
				(token->find("|!") != string::npos) ||
				(token->find("!|") != string::npos)) {
			return true;
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::getMetricPositionPoints -- Points for the metric
//     position of the arrival: 2 for metpos 1, 1 for metpos 2, else 0.
//

int Tool_autocadence::getMetricPositionPoints(int index) {
	if ((index < 0) || (index >= (int)m_metricPositions.size())) {
		return 0;
	}
	switch (m_metricPositions[index]) {
		case 1:  return 2;
		case 2:  return 1;
		default: return 0;
	}
}



//////////////////////////////
//
// Tool_autocadence::hasRealVoiceBassizans -- True when a single voice
//     carries the extremis bassizans leap: it attacks the arrival bass
//     pitch, and its own previous note is the previous extremis bass pitch.
//     A leap that only exists in the synthetic line (a voice transfer)
//     returns false.
//

bool Tool_autocadence::hasRealVoiceBassizans(HumdrumFile& infile, int index) {
	if ((index < 0) || (index >= (int)m_extremisB40.size())) {
		return false;
	}
	int arrivalB40 = m_extremisB40[index];
	int previousB40 = m_extremisPrevB40[index];
	if ((arrivalB40 <= 0) || (previousB40 <= 0)) {
		return false;
	}

	auto hasPitch = [](HTp token, int b40) -> bool {
		vector<string> subtokens = token->getSubtokens();
		for (const string& subtoken : subtokens) {
			if (Convert::kernToBase40(subtoken) == b40) {
				return true;
			}
		}
		return false;
	};

	for (int j=0; j<infile[index].getFieldCount(); j++) {
		HTp token = infile.token(index, j);
		if (!token->isKern()) {
			continue;
		}
		if (token->isNull() || token->isRest() || token->isSecondaryTiedNote()) {
			continue;
		}
		if (!hasPitch(token, arrivalB40)) {
			continue;
		}
		HTp prev = token->getPreviousToken();
		while (prev) {
			if (prev->isData() && !prev->isNull()) {
				break;
			}
			prev = prev->getPreviousToken();
		}
		if (!prev || prev->isRest()) {
			continue;
		}
		if (hasPitch(prev, previousB40)) {
			return true;
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::preparePlagalCadences -- Mark the arrival lines of
//     Plagal (IV-I) cadences in m_plagalArrival.  No suspension is needed.
//
//     The score is cut into triad slices: runs of consecutive sonorities
//     with the same triad in the triad analysis (getTriadicQuality(), as
//     used by the triad tool and --root).  Sonorities that are not full
//     triads (dyads, unisons, other chords) are ignored.  A slice ends when
//     a different triad starts, when all parts rest, at a double barline or
//     section label (*>), or at the end of the piece.  Only major and minor
//     slices can be the I or IV below, so a diminished or augmented slice
//     between them breaks the progression.
//
//     Two slices in a row (with no all-part rest between them) form a
//     Plagal (IV - I) cadence when, using the extremis lowest line as the bass:
//       - Last slice (I): its main bass note, the pitch class sounding the
//         longest in the slice, is the final.  The triad root is the final
//         (root position), and the final is in the bass at the arrival
//         point (the start of the slice).
//       - First slice (IV): the triad root is a fourth above the final,
//         and the bass touches that pitch class (root position at some point).
//       - The bass moves directly from the fourth to the final at the
//         arrival, down a perfect fourth or up a perfect fifth (or a
//         compound of these), with no rest or other note between them.
//       - These bass notes (the first slice's fourth and the final at the
//         arrival point) come from the same real voice: the voice sounding
//         the extremis note.
//       - In that voice, the arrival note is the last note of a section:
//         only rests (or nothing) come between it and a double barline,
//         a section label or the end of the piece.  Another note (even a
//         repeated final) before that disqualifies it.
//       - The last slice is at least as long as the IV slice (or the
//         bass final has a terminal long mark, so it is held longer).
//       - The last slice ends a section, or is longer than the slice that
//         follows it.  A section ends at the end of the piece, at an
//         all-part rest, or at a double barline or section label (*>)
//         where the slice ends.
//     The arrival is where the bass arrives on the final: the first line of
//     the last slice, or earlier when the final triad is delayed (such as
//     by a suspension) and the bass final is attacked during the IV
//     slice, then held into the final triad.  The IV slice is then
//     measured up to the bass arrival.
//
//     Slices are only built where a cadence is possible: around bass notes
//     that are approached by the Plagal bass leap and that end a section
//     in their voice (see hasPlagalBassLeap() and hasPlagalSectionEnd()).
//     The slices there are the same as a scan of the whole piece would
//     give (see findSliceWindowStart()).
//

void Tool_autocadence::preparePlagalCadences(HumdrumFile& infile) {
	m_plagalArrival.assign(infile.getLineCount(), false);
	prepareTerminalLong(infile);

	// Each candidate is the bass note at the arrival point (the extremis
	// note sounding where the I slice starts).  The criteria that only
	// need the bass line are checked first, so the triad slices are only
	// built around the few bass notes that pass them.  The bass leap is
	// two array lookups, so it is checked before the section ending.
	for (int e=1; e<(int)m_bassEvents.size(); e++) {
		if (!hasPlagalBassLeap(e)) {
			continue;
		}
		// The I slice starts while the bass note sounds, which can include
		// earlier zero-duration lines at the same time as its attack.
		const BassEvent& bass = m_bassEvents[e];
		int firstLine = bass.line;
		for (int i=bass.line-1; i>=0; i--) {
			if (!infile[i].isData()) {
				continue;
			}
			if (infile[i].getDurationFromStart() < bass.start) {
				break;
			}
			firstLine = i;
		}
		if (!hasPlagalSectionEnd(infile, e, firstLine)) {
			continue;
		}
		markPlagalSlices(infile, e, firstLine);
	}
}



//////////////////////////////
//
// Tool_autocadence::hasPlagalBassLeap -- True when the bass moves into
//     bass note eventIndex down a perfect fourth or up a perfect fifth (or
//     compounds), with no rest between them, and the two notes share a
//     real voice.
//

bool Tool_autocadence::hasPlagalBassLeap(int eventIndex) {
	if (eventIndex < 1) {
		return false;
	}
	const BassEvent& bass = m_bassEvents.at(eventIndex);
	int b40 = m_extremisB40.at(bass.line);
	int prevB40 = m_extremisPrevB40.at(bass.line);
	if ((b40 <= 0) || (prevB40 <= 0)) {
		return false; // no previous note, or a rest comes before this one
	}
	int leap = b40 - prevB40;
	if (!(((leap < 0) && (-leap % 40 == 17)) || ((leap > 0) && (leap % 40 == 23)))) {
		return false;
	}
	return (bass.voices & m_bassEvents[eventIndex-1].voices) != 0;
}



//////////////////////////////
//
// Tool_autocadence::hasPlagalSectionEnd -- True when, on a data line where
//     the I slice could start (while bass note eventIndex sounds), a voice
//     sounding the bass note and the note before it is on its last note
//     of a section.
//

bool Tool_autocadence::hasPlagalSectionEnd(HumdrumFile& infile, int eventIndex,
		int firstLine) {
	const BassEvent& bass = m_bassEvents.at(eventIndex);
	unsigned long long voices = bass.voices & m_bassEvents.at(eventIndex-1).voices;
	for (int i=firstLine; i<infile.getLineCount(); i++) {
		if (!infile[i].isData()) {
			continue;
		}
		if (infile[i].getDurationFromStart() >= bass.end) {
			break;
		}
		if (hasBassSectionEnd(infile, i, voices, bass.pc)) {
			return true;
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::markPlagalSlices -- Build the triad slices around bass
//     note eventIndex and mark each Plagal arrival whose I slice starts
//     while that note sounds.
//

void Tool_autocadence::markPlagalSlices(HumdrumFile& infile, int eventIndex,
		int firstLine) {
	const BassEvent& bass = m_bassEvents.at(eventIndex);
	int startLine = findSliceWindowStart(infile, firstLine);
	bool endQ = buildTriadSlices(infile, startLine, bass.end);
	assignSliceBass();
	for (int k=1; k<(int)m_slices.size(); k++) {
		if ((m_slices[k].start < bass.start) || (m_slices[k].start >= bass.end)) {
			continue;
		}
		bool lastSliceQ = (k == (int)m_slices.size() - 1);
		if (lastSliceQ && !endQ) {
			continue; // never happens: the window ends after the next slice
		}
		int arrivalLine = getPlagalArrivalLine(infile, k, lastSliceQ);
		if (arrivalLine >= 0) {
			m_plagalArrival.at(arrivalLine) = true;
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::isSliceTriad -- True when the line is a full triad
//     that can start or continue a triad slice.
//

bool Tool_autocadence::isSliceTriad(HumdrumFile& infile, int line) {
	const string& quality = getTriadQuality(infile, line);
	if ((quality != "M") && (quality != "m") && (quality != "d") && (quality != "A")) {
		return false;
	}
	return rootObservationToPitchClass(getTriadRoot(infile, line)) >= 0;
}



//////////////////////////////
//
// Tool_autocadence::isSectionBreakLine -- True for a double barline or a
//     section label (the lines that hasSectionBreak() looks for).
//

bool Tool_autocadence::isSectionBreakLine(HumdrumFile& infile, int line) {
	if (isDoubleBarline(infile, line)) {
		return true;
	}
	if (infile[line].isInterpretation()) {
		for (int j=0; j<infile[line].getFieldCount(); j++) {
			HTp token = infile.token(line, j);
			if ((token->compare(0, 2, "*>") == 0) &&
					(token->find('[') == string::npos)) {
				return true;
			}
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::findSliceWindowStart -- The line where the slice open
//     just before firstLine starts (the slice of the last triad before
//     firstLine), or 0 when there is no triad before it.  Starting from
//     there, buildTriadSlices() produces the same slices as a scan of the
//     whole piece.
//

int Tool_autocadence::findSliceWindowStart(HumdrumFile& infile, int firstLine) {
	// The last triad before firstLine (a line where all parts rest is never
	// a triad).
	int last = -1;
	for (int i=firstLine-1; i>=0; i--) {
		if (infile[i].isData() && isSliceTriad(infile, i)) {
			last = i;
			break;
		}
	}
	if (last < 0) {
		return 0;
	}
	// Its slice starts at the earliest triad with the same root before it,
	// with no all-part rest, section break or other triad between them.
	string root = getTriadRoot(infile, last);
	int sliceStart = last;
	for (int i=last-1; i>=0; i--) {
		if (!infile[i].isData()) {
			if (isSectionBreakLine(infile, i)) {
				break;
			}
			continue;
		}
		if (getPitchClassMask(infile, i) == 0) {
			break;
		}
		if (!isSliceTriad(infile, i)) {
			continue;
		}
		if (getTriadRoot(infile, i) != root) {
			break;
		}
		sliceStart = i;
	}
	return sliceStart;
}



//////////////////////////////
//
// Tool_autocadence::buildTriadSlices -- Cut the score into triad slices
//     (see preparePlagalCadences()) in m_slices, starting at startLine
//     with no slice open.  Stops after closing the first slice that starts
//     at or after stopTime.  Returns true when the end of the piece was
//     reached.
//

bool Tool_autocadence::buildTriadSlices(HumdrumFile& infile, int startLine,
		HumNum stopTime) {
	m_slices.clear();
	TriadSlice current;
	bool openQ = false;

	auto closeSlice = [&](HumNum endTime, int endLine) {
		if (openQ) {
			current.end = endTime;
			current.endLine = endLine;
			m_slices.push_back(current);
			openQ = false;
		}
	};
	auto doneQ = [&]() {
		return !m_slices.empty() && (m_slices.back().start >= stopTime);
	};

	for (int i=startLine; i<infile.getLineCount(); i++) {
		if (!infile[i].isData()) {
			if (openQ && hasSectionBreak(infile, i + 1) && !hasSectionBreak(infile, i)) {
				// A double barline or section label ends the slice.
				current.sectionEndQ = true;
				closeSlice(infile[i].getDurationFromStart(), i);
				if (doneQ()) {
					return false;
				}
			}
			continue;
		}
		HumNum time = infile[i].getDurationFromStart();
		int pcMask = getPitchClassMask(infile, i);
		if (pcMask == 0) {
			// All parts rest.
			closeSlice(time, i);
			if (doneQ()) {
				return false;
			}
			continue;
		}
		if (!isSliceTriad(infile, i)) {
			// Not a full triad: ignored.
			continue;
		}
		const string& root = getTriadRoot(infile, i);
		if (openQ && (current.root == root)) {
			continue;
		}
		closeSlice(time, i);
		if (doneQ()) {
			return false;
		}
		current = TriadSlice();
		current.startLine = i;
		current.start     = time;
		current.root      = root;
		current.rootPc    = rootObservationToPitchClass(root);
		current.quality   = getTriadQuality(infile, i);
		current.majorQ    = (current.quality == "M") || (current.quality == "A");
		openQ = true;
	}
	closeSlice(infile.getScoreDuration(), infile.getLineCount());
	return true;
}



//////////////////////////////
//
// Tool_autocadence::assignSliceBass -- Bass time per pitch class in each
//     slice of m_slices (slices and bass events are both in time order and
//     do not overlap).
//

void Tool_autocadence::assignSliceBass(void) {
	int first = 0;
	for (TriadSlice& slice : m_slices) {
		while ((first < (int)m_bassEvents.size()) &&
				(m_bassEvents[first].end <= slice.start)) {
			first++;
		}
		HumNum longest = 0;
		for (int j=first; j<(int)m_bassEvents.size(); j++) {
			const BassEvent& bass = m_bassEvents[j];
			if (bass.start >= slice.end) {
				break;
			}
			HumNum start = (bass.start > slice.start) ? bass.start : slice.start;
			HumNum end   = (bass.end   < slice.end)   ? bass.end   : slice.end;
			if (end <= start) {
				continue;
			}
			slice.bassDur[bass.pc] += end - start;
			slice.bassVoices[bass.pc] |= bass.voices;
			if ((bass.start <= slice.start) && (bass.end > slice.start)) {
				slice.startBassPc = bass.pc;
				slice.startBassVoices = bass.voices;
				slice.startBassLine = bass.line;
				slice.startBassTime = bass.start;
			}
			// Ties go to the pitch class heard first.
			if (slice.bassDur[bass.pc] > longest) {
				longest = slice.bassDur[bass.pc];
				slice.mainBassPc = bass.pc;
			}
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::getPlagalArrivalLine -- The arrival line when slices
//     k-1 (IV) and k (I) of m_slices form a Plagal cadence, otherwise -1.
//     lastSliceQ: slice k is the last slice of the piece.
//

int Tool_autocadence::getPlagalArrivalLine(HumdrumFile& infile, int k,
		bool lastSliceQ) {
	const TriadSlice& plagal  = m_slices[k-1];
	const TriadSlice& arrival = m_slices[k];
	auto majorMinor = [](const TriadSlice& slice) {
		return (slice.quality == "M") || (slice.quality == "m");
	};
	int final = arrival.mainBassPc;
	int fourth = (final + 5) % 12;
	// The bass may arrive on the final before the final triad sounds
	// (such as under a suspension): attacked during the IV slice
	// and held into the final triad.
	bool bassFirstQ = (arrival.startBassTime > plagal.start) &&
			(arrival.startBassTime < arrival.start);
	// The IV and I slices must be consecutive: no all-part rest between
	// them, and the IV not ended by a section break.
	if (plagal.sectionEndQ || (plagal.end != arrival.start)) {
		return -1;
	}
	if (!majorMinor(plagal) || !majorMinor(arrival)) {
		return -1;
	}
	if ((final < 0) || (arrival.rootPc != final)) {
		return -1;
	}
	// The final must be in the bass at the arrival point itself.
	if (arrival.startBassPc != final) {
		return -1;
	}
	if ((plagal.rootPc != fourth) || (plagal.bassDur[fourth] <= 0)) {
		return -1;
	}
	// The bass notes above must all come from the same real voice.
	unsigned long long voices = plagal.bassVoices[fourth] & arrival.startBassVoices;
	if (voices == 0) {
		return -1;
	}
	// The bass moves directly from the fourth to the final, down a
	// perfect fourth or up a perfect fifth (or compounds), in that voice.
	int bassLine = arrival.startBassLine;
	int b40 = (bassLine >= 0) ? m_extremisB40.at(bassLine) : 0;
	int prevB40 = (bassLine >= 0) ? m_extremisPrevB40.at(bassLine) : 0;
	if ((b40 <= 0) || (prevB40 <= 0)) {
		return -1; // no previous note, or a rest comes before the final
	}
	int leap = b40 - prevB40;
	if (!(((leap < 0) && (-leap % 40 == 17)) || ((leap > 0) && (leap % 40 == 23)))) {
		return -1;
	}
	unsigned long long prevVoices = 0;
	for (int j=1; j<(int)m_bassEvents.size(); j++) {
		if (m_bassEvents[j].line == bassLine) {
			prevVoices = m_bassEvents[j-1].voices;
			break;
		}
	}
	voices &= prevVoices;
	if (voices == 0) {
		return -1;
	}
	// The arrival note ends a section in the bass voice.
	if (!hasBassSectionEnd(infile, arrival.startLine, voices, final)) {
		return -1;
	}
	// The arrival point is where the bass arrives on the final.
	int    arrivalLine = arrival.startLine;
	HumNum arrivalTime = arrival.start;
	if (bassFirstQ) {
		arrivalLine = arrival.startBassLine;
		arrivalTime = arrival.startBassTime;
	}
	HumNum arrivalDur = arrival.end - arrivalTime;
	// A bass final with a terminal long mark is held beyond its written
	// duration, so it is long enough.
	if ((arrivalDur < (arrivalTime - plagal.start)) &&
			!hasTerminalLongBass(infile, arrival.startLine, voices, final)) {
		return -1;
	}
	bool sectionEndQ = arrival.sectionEndQ || lastSliceQ ||
			(m_slices[k+1].start != arrival.end) || // all-part rest follows
			hasSectionBreak(infile, arrival.endLine);
	if (!sectionEndQ) {
		const TriadSlice& next = m_slices[k+1];
		if (arrivalDur <= (next.end - next.start)) {
			return -1;
		}
	}
	return arrivalLine;
}



//////////////////////////////
//
// Tool_autocadence::prepareTerminalLong -- Store the **kern signifier for
//     terminal longs from the file's RDF records (such as "l" for
//     !!!RDF**kern: l = terminal long), as Tool_kern2mens does.
//

void Tool_autocadence::prepareTerminalLong(HumdrumFile& infile) {
	m_terminalLong.clear();
	HumRegex hre;
	for (int i=infile.getLineCount() - 1; i>=0; i--) {
		if (infile[i].hasSpines() || !infile[i].isReferenceRecord()) {
			continue;
		}
		if (infile[i].getReferenceKey() != "RDF**kern") {
			continue;
		}
		string value = infile[i].getReferenceValue();
		if (hre.search(value, "^\\s*([^\\s]+)\\s*=\\s*(.*)\\s*$")) {
			string signifier  = hre.getMatch(1);
			string definition = hre.getMatch(2);
			if (hre.search(definition, "terminal\\s+long") ||
					hre.search(definition, "long\\s+note")) {
				m_terminalLong = signifier;
				return;
			}
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::hasTerminalLongBass -- True when, in one of the given
//     voices (track bits) sounding pitch class pc on the given line, that
//     note (or one of its tied parts) has the terminal long signifier.
//

bool Tool_autocadence::hasTerminalLongBass(HumdrumFile& infile, int line,
		unsigned long long voices, int pc) {
	if (m_terminalLong.empty()) {
		return false;
	}
	for (int j=0; j<infile[line].getFieldCount(); j++) {
		HTp token = infile.token(line, j);
		if (!token->isKern() || (token->getTrack() >= 64) ||
				!((voices >> token->getTrack()) & 1ULL)) {
			continue;
		}
		HTp note = token->isNull() ? token->resolveNull() : token;
		if (!note || note->isNull() || note->isRest()) {
			continue;
		}
		vector<int> pitches;
		note->getMidiPitches(pitches);
		bool foundQ = false;
		for (int pitch : pitches) {
			int m = std::abs(pitch);
			if ((m > 0) && ((m % 12) == pc)) {
				foundQ = true;
			}
		}
		if (!foundQ) {
			continue;
		}
		// Back up to the attack, then check every tied part.
		while (note && note->isSecondaryTiedNote()) {
			note = note->getPreviousNNDT();
		}
		while (note) {
			if (note->find(m_terminalLong) != string::npos) {
				return true;
			}
			HTp next = note->getNextNNDT();
			if (!next || !next->isSecondaryTiedNote()) {
				break;
			}
			note = next;
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::hasBassSectionEnd -- True when, in one of the given
//     voices (track bits) sounding pitch class pc on the given line, that
//     note is the voice's last note before a double barline or section
//     label (*>), or the end of the piece.  Tied continuations are part of
//     the note, and rests may follow it; any new attack (including a
//     repeated note) before the section ends disqualifies it.
//

bool Tool_autocadence::hasBassSectionEnd(HumdrumFile& infile, int line,
		unsigned long long voices, int pc) {
	for (int j=0; j<infile[line].getFieldCount(); j++) {
		HTp token = infile.token(line, j);
		if (!token->isKern() || (token->getTrack() >= 64) ||
				!((voices >> token->getTrack()) & 1ULL)) {
			continue;
		}
		HTp note = token->isNull() ? token->resolveNull() : token;
		if (!note || note->isNull() || note->isRest()) {
			continue;
		}
		vector<int> pitches;
		note->getMidiPitches(pitches);
		bool foundQ = false;
		for (int pitch : pitches) {
			int m = std::abs(pitch);
			if ((m > 0) && ((m % 12) == pc)) {
				foundQ = true;
			}
		}
		if (!foundQ) {
			continue;
		}
		HTp next = note->getNextNNDT();
		while (next && next->isSecondaryTiedNote()) {
			note = next;
			next = next->getNextNNDT();
		}
		// Rests may follow before the section ends.
		while (next && next->isRest()) {
			next = next->getNextNNDT();
		}
		if (!next) {
			return true; // last note of the piece in this voice
		}
		// A section break between the arrival note and the next note.
		if (hasSectionBreakBetween(infile, note->getLineIndex(), next->getLineIndex())) {
			return true;
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::isPlagalArrival -- True when a Plagal cadence arrives
//     on this line (see preparePlagalCadences()).
//

bool Tool_autocadence::isPlagalArrival(int index) {
	if ((index < 0) || (index >= (int)m_plagalArrival.size())) {
		return false;
	}
	return m_plagalArrival[index];
}



//////////////////////////////
//
// Tool_autocadence::hasSectionBreakBetween -- True when a double barline
//     or a section label (*>name) comes after line startLine and before
//     line endLine.  Cadences are not detected across such a boundary.
//

bool Tool_autocadence::hasSectionBreakBetween(HumdrumFile& infile,
		int startLine, int endLine) {
	if (startLine < 0) {
		startLine = 0;
	}
	if (endLine > infile.getLineCount()) {
		endLine = infile.getLineCount();
	}
	for (int i=startLine+1; i<endLine; i++) {
		if (isDoubleBarline(infile, i)) {
			return true;
		}
		if (infile[i].isInterpretation()) {
			for (int k=0; k<infile[i].getFieldCount(); k++) {
				HTp label = infile.token(i, k);
				if ((label->compare(0, 2, "*>") == 0) &&
						(label->find('[') == string::npos)) {
					return true;
				}
			}
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::hasSectionBreak -- True when a double barline or a
//     section label (*>name) comes just before the given line, after the
//     last data line before it.  Used to test whether a triad slice ends
//     a section; endLine is the line where the slice ends.
//

bool Tool_autocadence::hasSectionBreak(HumdrumFile& infile, int endLine) {
	if (endLine > infile.getLineCount()) {
		endLine = infile.getLineCount();
	}
	for (int i=endLine-1; i>=0; i--) {
		if (infile[i].isData()) {
			return false;
		}
		if (isDoubleBarline(infile, i)) {
			return true;
		}
		if (infile[i].isInterpretation()) {
			for (int j=0; j<infile[i].getFieldCount(); j++) {
				HTp token = infile.token(i, j);
				if ((token->compare(0, 2, "*>") == 0) &&
						(token->find('[') == string::npos)) {
					return true;
				}
			}
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::getPitchClassMask -- Pitch classes sounding on a data
//     line, including notes sustained into it, as bits (bit 0 = C).
//     Returns 0 when all parts rest.
//

int Tool_autocadence::getPitchClassMask(HumdrumFile& infile, int index) {
	int mask = 0;
	vector<int> midis = infile[index].getMidiPitchesResolveNull();
	for (int midi : midis) {
		int m = (midi < 0) ? -midi : midi;
		if (m > 0) {
			mask |= 1 << (m % 12);
		}
	}
	return mask;
}



//////////////////////////////
//
// Tool_autocadence::prepareExtremisBass -- Get the synthetic lowest-line
//     events from Tool_extremis, then store the melodic interval from the
//     previous event on the input line where each note event starts.
//     Continuation lines of an event (null tokens and tie sustainations)
//     keep 0 so cadence labels only apply to the bass arrival.
//

void Tool_autocadence::prepareExtremisBass(HumdrumFile& infile) {
	m_extremisLastmel.clear();
	m_extremisLastmel.resize(infile.getLineCount(), 0);
	m_extremisPrevB40.clear();
	m_extremisPrevB40.resize(infile.getLineCount(), 0);
	m_extremisB40.clear();
	m_extremisB40.resize(infile.getLineCount(), 0);

	Tool_extremis extremis;
	vector<Tool_extremis::SynthEvent> events;
	extremis.getEvents(infile, events);

	m_bassEvents.clear();
	for (const Tool_extremis::SynthEvent& event : events) {
		if (event.isRest || (event.b40 <= 0)) {
			continue;
		}
		BassEvent bass;
		bass.line  = event.startLine;
		bass.start = infile[event.startLine].getDurationFromStart();
		bass.end   = bass.start + event.duration;
		int midi   = Convert::base40ToMidiNoteNumber(event.b40);
		bass.pc    = midi % 12;
		// Real voices sounding this lowest note where the event starts.
		for (int j=0; j<infile[event.startLine].getFieldCount(); j++) {
			HTp token = infile.token(event.startLine, j);
			if (!token->isKern()) {
				continue;
			}
			HTp note = token->isNull() ? token->resolveNull() : token;
			if (!note || note->isNull() || note->isRest()) {
				continue;
			}
			vector<int> pitches;
			note->getMidiPitches(pitches);
			for (int pitch : pitches) {
				if ((std::abs(pitch) == midi) && (token->getTrack() < 64)) {
					bass.voices |= 1ULL << token->getTrack();
				}
			}
		}
		m_bassEvents.push_back(bass);
	}

	for (int i=1; i<(int)events.size(); i++) {
		const Tool_extremis::SynthEvent& event = events[i];
		const Tool_extremis::SynthEvent& previous = events[i-1];
		if (event.isRest || previous.isRest) {
			// Intervals into or out of a rest are "R" (stored as 0).
			continue;
		}
		m_extremisB40.at(event.startLine) = event.b40;
		m_extremisPrevB40.at(event.startLine) = previous.b40;
		string iname = getIntervalName(to_string(event.b40 - previous.b40));
		int value = 0;
		if (iname != "R") {
			try {
				value = stoi(iname);
			} catch (...) {
				value = 0;
			}
		}
		m_extremisLastmel.at(event.startLine) = value;
	}
}



//////////////////////////////
//
// Tool_autocadence::hasIncorrectBassizans -- True when the extremis lowest
//     line attacks at this slice, approached by a falling fifth (-5) or a
//     rising fourth (4), including compound equivalents (e.g. rising 11th,
//     falling 12th) and voice transfers.
//

bool Tool_autocadence::hasIncorrectBassizans(int index) {
	if ((index < 0) || (index >= (int)m_extremisLastmel.size())) {
		return false;
	}
	int lastmel = m_extremisLastmel[index];
	// Reduce compound diatonic intervals by octave (7) into a simple form.
	// 11→4, 18→4, -12→-5, etc.
	int n = lastmel;
	while (n > 8) {
		n -= 7;
	}
	while (n < -8) {
		n += 7;
	}
	if ((n == 4) || (n == -5)) {
		return true;
	}
	// getIntervalName leaves some compound base-40 diffs unmapped (P11=57,
	// P12=63, …).  Treat those as rising-fourth / falling-fifth classes.
	int rem = std::abs(lastmel) % 40;
	if ((lastmel > 0) && (rem == 17)) {
		return true;  // rising perfect fourth (+ octaves)
	}
	if ((lastmel < 0) && (rem == 23)) {
		return true;  // falling perfect fifth (+ octaves)
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::hasClosingVoicesAtArrival -- True when the closing-voice
//     count at the cadential arrival is greater than 0.  A 0 (or non-data
//     line) blocks the Cadenze Semplici label.
//

bool Tool_autocadence::hasClosingVoicesAtArrival(int index) {
	if ((index < 0) || (index >= (int)m_closingCounts.size())) {
		return false;
	}
	return m_closingCounts[index] > 0;
}



//////////////////////////////
//
// Tool_autocadence::hasNoEnsuingSuspension -- True when no voice has a
//     suspension or agent label (s, g, S, G) from the cadential arrival
//     through two minims later, inclusive of both endpoints.  A minim is a
//     half note (Humdrum duration 2).
//

bool Tool_autocadence::hasNoEnsuingSuspension(HumdrumFile& infile, int index) {
	if ((index < 0) || (index >= infile.getLineCount())) {
		return false;
	}

	HumNum start = infile[index].getDurationFromStart();
	HumNum stop  = start + HumNum(4);  // two minims later

	for (int i=index; i<infile.getLineCount(); i++) {
		if (!infile[i].isData()) {
			continue;
		}
		HumNum t = infile[i].getDurationFromStart();
		if (t > stop) {
			break;
		}
		for (int j=0; j<infile[i].getFieldCount(); j++) {
			HTp token = infile.token(i, j);
			if (!token->isKern()) {
				continue;
			}
			if (isSuspensionLabel(token->getValue("auto", "dissonance"))) {
				return false;
			}
		}
	}
	return true;
}



//////////////////////////////
//
// Tool_autocadence::isSuspensionLabel -- True for suspension-family labels
//     from the dissonance analysis: binary/ternary suspension or agent
//     (s/S/g/G), fake suspension (f/F), or suspension without agent (m/M).
//

bool Tool_autocadence::isSuspensionLabel(const string& label) {
	if (label.empty()) {
		return false;
	}
	for (char c : label) {
		if ((c == 's') || (c == 'S') || (c == 'g') || (c == 'G') ||
				(c == 'f') || (c == 'F') || (c == 'm') || (c == 'M')) {
			return true;
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::isCadentialSuspensionPair -- True when this sounding
//     voice pair should open a cadence-formula search:
//       * s/S only against a paired g/G (patient against agent)
//       * m/M (suspension without agent) against any other sounding voice
//

bool Tool_autocadence::isCadentialSuspensionPair(HTp lower, HTp upper) {
	if ((!lower) || (!upper)) {
		return false;
	}
	string dissL = lower->getValue("auto", "dissonance");
	string dissU = upper->getValue("auto", "dissonance");

	auto hasChars = [](const string& label, const char* chars) -> bool {
		if (label.empty()) {
			return false;
		}
		for (char c : label) {
			for (const char* p = chars; *p; p++) {
				if (c == *p) {
					return true;
				}
			}
		}
		return false;
	};

	// Suspension without agent: pair with any other sounding voice.
	if (hasChars(dissL, "mM") || hasChars(dissU, "mM")) {
		return true;
	}

	// Normal suspension: patient (s/S) only against agent (g/G).
	bool patientL = hasChars(dissL, "sS");
	bool patientU = hasChars(dissU, "sS");
	bool agentL   = hasChars(dissL, "gG");
	bool agentU   = hasChars(dissU, "gG");
	return (patientL && agentU) || (patientU && agentL);
}



//////////////////////////////
//
// Tool_autocadence::hasPreviousMajorSonority -- True when the last --root
//     observation before the arrival starts with an uppercase letter, which
//     is the proxy for a major triad or a major third.
//

bool Tool_autocadence::hasPreviousMajorSonority(HumdrumFile& infile, int index) {
	for (int i=index-1; i>=0; i--) {
		if (i >= (int)m_root.size()) {
			continue;
		}
		const string& root = getTriadRoot(infile, i);
		if (root.empty() || (root == ".")) {
			continue;
		}
		return isUppercaseRootObservation(root);
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::isUppercaseRootObservation -- True when a --root token
//     contains an alphabetic pitch letter that is uppercase.
//

bool Tool_autocadence::isUppercaseRootObservation(const string& root) {
	for (unsigned char c : root) {
		if (std::isalpha(c)) {
			return std::isupper(c);
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::hasLeadingToneToRoot -- True when a voice attacks the
//     arrival-chord root at the cadential arrival, approached in that same
//     voice by a rising semitone (the leading tone).  A leading tone that
//     merely sounds in another voice, or that does not resolve in the same
//     voice, does not count.  A unison/octave arrival has no --root token;
//     the shared sounding pitch class is still treated as the root.
//

bool Tool_autocadence::hasLeadingToneToRoot(HumdrumFile& infile, int index) {
	if ((index < 0) || (index >= infile.getLineCount())) {
		return false;
	}
	if (!infile[index].isData()) {
		return false;
	}

	int rootPc = arrivalRootPitchClass(infile, index);
	if (rootPc < 0) {
		return false;
	}

	for (int j=0; j<infile[index].getFieldCount(); j++) {
		HTp token = infile.token(index, j);
		if (!token->isKern()) {
			continue;
		}
		if (token->isNull() || token->isRest() || token->isSecondaryTiedNote()) {
			continue;
		}

		vector<int> arrivalMidi = token->getMidiPitches();
		HTp prev = token->getPreviousToken();
		while (prev) {
			if (prev->isData() && !prev->isNull()) {
				break;
			}
			prev = prev->getPreviousToken();
		}
		if (!prev || prev->isRest()) {
			continue;
		}
		vector<int> prevMidi = prev->getMidiPitches();

		for (int arrival : arrivalMidi) {
			int arr = arrival < 0 ? -arrival : arrival;
			if (arr <= 0) {
				continue;
			}
			if ((arr % 12) != rootPc) {
				continue;
			}
			for (int previous : prevMidi) {
				int pre = previous < 0 ? -previous : previous;
				if (pre <= 0) {
					continue;
				}
				if (arr - pre == 1) {
					return true;
				}
			}
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::arrivalRootPitchClass -- Pitch class (C=0) of the
//     arrival sonority.  Prefer the --root observation; when that is missing
//     (unison/octave arrivals print "."), use the single shared sounding
//     pitch class.  Mixed unclassified sonorities return -1.
//

int Tool_autocadence::arrivalRootPitchClass(HumdrumFile& infile, int index) {
	if (index < 0 || index >= infile.getLineCount()) {
		return -1;
	}
	if (index < (int)m_root.size()) {
		int rootPc = rootObservationToPitchClass(getTriadRoot(infile, index));
		if (rootPc >= 0) {
			return rootPc;
		}
	}

	vector<int> midis = infile[index].getMidiPitchesResolveNull();
	int found = -1;
	for (int midi : midis) {
		int m = midi < 0 ? -midi : midi;
		if (m <= 0) {
			continue;
		}
		int pc = m % 12;
		if (found < 0) {
			found = pc;
		} else if (found != pc) {
			return -1;
		}
	}
	return found;
}



//////////////////////////////
//
// Tool_autocadence::rootObservationToPitchClass -- Pitch class (C=0) of a
//     --root token such as "F", "B♭", or "g".  Returns -1 if none.
//

int Tool_autocadence::rootObservationToPitchClass(const string& root) {
	if (root.empty() || (root == ".")) {
		return -1;
	}

	int pc = -1;
	int i = 0;
	for (; i<(int)root.size(); i++) {
		char letter = std::toupper((unsigned char)root[i]);
		switch (letter) {
			case 'C': pc =  0; break;
			case 'D': pc =  2; break;
			case 'E': pc =  4; break;
			case 'F': pc =  5; break;
			case 'G': pc =  7; break;
			case 'A': pc =  9; break;
			case 'B': pc = 11; break;
			default: continue;
		}
		i++;
		break;
	}
	if (pc < 0) {
		return -1;
	}

	while (i < (int)root.size()) {
		if (root[i] == '#') {
			pc++;
			i++;
			continue;
		}
		if (root[i] == '-') {
			pc--;
			i++;
			continue;
		}
		if (root.compare(i, 3, "\u266D") == 0) { // ♭
			pc--;
			i += 3;
			continue;
		}
		if (root.compare(i, 3, "\u266F") == 0) { // ♯
			pc++;
			i += 3;
			continue;
		}
		break;
	}

	pc %= 12;
	if (pc < 0) {
		pc += 12;
	}
	return pc;
}



//////////////////////////////
//
// Tool_autocadence::getPhrygian -- true when addMatchToScore marked a
//     formula as Phrygian: A/a with first harmonic ±6 (aug. 4th), or else
//     T/t/z with first harmonic ±1 or ±11.  A/a short-circuits the
//     tenorizans test for that match.
//

bool Tool_autocadence::getPhrygian(HumdrumFile& infile, int index) {
	for (int i=0; i<infile[index].getFieldCount(); i++) {
		HTp token = infile[index].token(i);
		if (!token->getValue("auto", "phrygian").empty()) {
			return true;
		}
	}
	return false;
}



//////////////////////////////
//
// Tool_autocadence::getSignedSemitoneHarmonic -- Signed MIDI-semitone
//     harmonic interval between lower-staff and upper-staff notes of a
//     cadence-formula slice, reduced modulo 12 into [-11, 11].  Unison
//     and octave map to 0.  Returns 0 if either pitch is missing.
//

int Tool_autocadence::getSignedSemitoneHarmonic(HTp lower, HTp upper) {
	auto firstMidi = [](HTp token) -> int {
		vector<int> midis = token->getMidiPitchesResolveNull();
		for (int midi : midis) {
			int absMidi = midi < 0 ? -midi : midi;
			if (absMidi > 0) {
				return absMidi;
			}
		}
		return 0;
	};

	int midiL = firstMidi(lower);
	int midiU = firstMidi(upper);
	if ((midiL == 0) || (midiU == 0)) {
		return 0;
	}
	return (midiU - midiL) % 12;
}


//////////////////////////////
//
// Tool_autocadence::sortUniqueChars --  Put *izans in alphabetical order
//   (capital frst and unique).
//

std::string Tool_autocadence::sortUniqueChars(const std::string& input) {
	std::set<char> uppers;
	std::set<char> lowers;

	std::stringstream ss(input);
	std::string token;

	while (std::getline(ss, token, ',')) {
		if (token.empty()) {
			continue;
		}

		char c = token[0];
		if (std::isupper((unsigned char)c)) {
			uppers.insert(c);
		} else if (std::islower((unsigned char)c)) {
			lowers.insert(c);
		}
	}

	std::string output;
	for (char c : uppers) {
		output += c;
	}
	for (char c : lowers) {
		output += c;
	}

	return output;
}


//////////////////////////////
//
// Tool_cadence::getDissonanceNames --
//

string Tool_autocadence::getDissonanceNames(const string& input) {
	HumRegex hre;
	string output;
	vector<string> pieces;
	hre.split(pieces, input, "[^A-Za-z]");
	map<string, bool> found;
	int counter = 0;
	for (int i=0; i<(int)pieces.size(); i++) {
		if (pieces[i].empty()) {
			continue;
		}
		if (found[pieces[i]] == true) {
			continue;
		}
		found[pieces[i]] = true;
		string name = m_dissonanceNames[pieces[i]];
		if (name.empty()) {
			name = pieces[i];
		}
		if (counter > 0) {
			output += ", ";
		}
		output += name;
	}
	return output;
}



//////////////////////////////
//
// Tool_autocadence::getFunctionNames -- convert CVF name list into a popup title string.
//     The names can be postfixed with the cadence formula index number.
//        Example: C73,C29
//     In this case the output will be "Cantizans".  
//        Example: C73,T29
//     In this case the output will be "Cantizans, Tenorzans".
//

string Tool_autocadence::getFunctionNames(const string& input) {
	HumRegex hre;
	string output;
	vector<string> pieces;
	hre.split(pieces, input, "[^A-Za-z]");
	map<string, bool> found;
	int counter = 0;
	for (int i=0; i<(int)pieces.size(); i++) {
		if (pieces[i].empty()) {
			continue;
		}
		if (found[pieces[i]] == true) {
			continue;
		}
		found[pieces[i]] = true;
		string name = m_functionNames[pieces[i]];
		if (name.empty()) {
			name = pieces[i];
		}
		if (counter > 0) {
			output += ", ";
		}
		output += name;
	}
	return output;
}



//////////////////////////////
//
// Tool_autocadence::printIntervalLine --
//

void Tool_autocadence::printIntervalLine(HumdrumFile& infile, int index, int kcount, const string& tok) {
	stringstream line;
	int fcount = infile[index].getFieldCount();
	for (int i=0; i<fcount; i++) {
		HTp token = infile.token(index, i);
		if (i != 0) {
			line << "\t";
		}
		line << token;
		if (!token->isKern()) {
			continue;
		}
		int track = token->getTrack();
		int ntrack = 0;
		if (i < fcount - 1) {
			ntrack = infile.token(index, i+1)->getTrack();
		}
		if (track == ntrack) {
			continue;
		}
		if (kcount > 0) {
			int vindex = m_trackToVoiceIndex.at(track);
			int tcount = kcount - vindex - 1;
			for (int j=0; j<tcount; j++) {
				line << "\t" << tok;
			}
		}
	}
	m_humdrum_text << line.str() << endl;
}



//////////////////////////////
//
// Tool_autocadence::preparePitchInfo -- Fill in the m_pitches and m_lowestPitch
//     variables.  These are used to generate the counterpoing interval
//     information later.  Gets the lowest pitch for each sonority in the
//     score.   First extract all diatonic note numbers into a parallel
//     structure to the Humdrum file (for computational efficiency).  This
//     function also store diatonic pitches for each note in the score,
//     in a 2-D array that matches the dimensions of the score (so that
//     the pitches do not have to be recalculated later for generating
//     interval chains for searching for cadence patterns.
//

void Tool_autocadence::preparePitchInfo(HumdrumFile& infile) {
	// First extract the diatonic pitches:
	prepareDiatonicPitches(infile);

	// Now find the lowest sounding pitch for each data row in the file:
	prepareLowestPitches(infile);
}



//////////////////////////////
//
// Tool_autocadence::prepareLowestPitches -- Find the lowest sounding pitch for
//     each data row in the file.  The pitch is given as a non-negative integer,
//     with middle C being 28 (7 * 4).  Rests are 0.
//

void Tool_autocadence::prepareLowestPitches(HumdrumFile& infile) {
	m_lowestPitch.clear();
	m_lowestPitch.resize(m_pitches.size());
	// -1 = unset; first sounding pitch on the line replaces it.
	std::fill(m_lowestPitch.begin(), m_lowestPitch.end(), -1);

	m_lowestPitchIndex.clear();
	m_lowestPitchIndex.resize(m_pitches.size());
	std::fill(m_lowestPitchIndex.begin(), m_lowestPitchIndex.end(), 0);

	for (int line=0; line<(int)m_pitches.size(); line++) {
		HTp token = infile.token(line, 0);
		if (!token->getOwner()->hasSpines()) {
			continue;
		}
		for (int j=0; j<(int)m_pitches[line].size(); j++) {
			// Using abs since negative integers represent sustained notes:
			int b7 = std::abs(m_pitches.at(line).at(j));
			if (b7 > 0) {
				// Warning: Not assuming chords
				if (m_lowestPitch.at(line) == -1) {
					m_lowestPitch.at(line) = b7;
					m_lowestPitchIndex.at(line) = j;
				} else if (b7 < m_lowestPitch.at(line)) {
					m_lowestPitch.at(line) = b7;
					m_lowestPitchIndex.at(line) = j;
				}
			}

		}
		if (m_lowestPitch.at(line) == -1) {
			m_lowestPitch.at(line) = 0;
			continue;
		}
		HTp ltoken = infile.token(line, m_lowestPitchIndex.at(line));
		ltoken->setValue("auto", "lowest", "xxx");
		//cerr << ">>>>>>>> LINE : " << line << endl;
		//cerr << "TOKEN: " << ltoken << endl;
		////cerr << "!!LOWEST: " << m_lowestPitch.at(line) << "\tINDEX: " << m_lowestPitchIndex.at(line) << endl;
	}

}



//////////////////////////////
//
// Tool_autocadence::prepareTrackToVoiceIndex --
//

void Tool_autocadence::prepareTrackToVoiceIndex(HumdrumFile& infile, vector<HTp> kspines) {
	m_trackToVoiceIndex.resize(infile.getMaxTrack() + 1);
	fill(m_trackToVoiceIndex.begin(), m_trackToVoiceIndex.end(), -1);
	for (int i=0; i<(int)kspines.size(); i++) {
		int track = kspines[i]->getTrack();
		m_trackToVoiceIndex.at(track) = i;
	}
}



//////////////////////////////
//
// Tool_autocadence::prepareIntervalInfo -- Generate intervals used in analysis.
//      m_pitches and m_lowestSlidePitch variables need to be filled in before
//      calling this function.
//
void Tool_autocadence::prepareIntervalInfo(HumdrumFile& infile) {

	// Initialize space to store counterpoint intervals:
	//    hint_mintL:mintU
	//    hint = harmonic interval between two parts
	//    mintL = melodic interval to next note in lower part
	//    mintH = melodic interval to next note in upper part
	//    Intervals are diatonic in the range from 1 to 8 (8 = octave or two octaves, etc.)

	vector<HTp> kspines = infile.getKernSpineStartList();
	prepareTrackToVoiceIndex(infile, kspines);

	// Initialize space for interval strings:
	m_intervals.clear();
	m_intervals.resize(infile.getLineCount());
	for (int i=0; i<(int)m_intervals.size(); i++) {
		int vcount = (int)kspines.size();
		m_intervals[i].resize(vcount);
		for (int j=0; j<vcount; j++) {
			int pcount = vcount - j - 1;
			m_intervals[i][j].resize(pcount);
			for (int k=0; k<pcount; k++) {
				std::get<1>(m_intervals[i][j][k]) = NULL;
				std::get<2>(m_intervals[i][j][k]) = NULL;
			}
		}
	}

	for (int i=0; i<(int)kspines.size()-1; i++) {
		for (int j=i+1; j<(int)kspines.size(); j++) {
			generateCounterpointStrings(kspines, i, j);
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::prepareDiatonicPitches -- Extract the absolute diatonic pitches
//      from the score.  These are stored in m_pitches which is a 2-D array that
//      matches the dimentions of the score.  Middle C is number 28 (7 * 4), rests
//      are 0, and sustained notes are negative pitches.
//

void Tool_autocadence::prepareDiatonicPitches(HumdrumFile& infile) {
	m_pitches.clear();
	m_pitches.resize(infile.getLineCount());
	for (int i=0; i<infile.getLineCount(); i++) {
		m_pitches.at(i).resize(infile[i].getFieldCount());
		std::fill(m_pitches[i].begin(), m_pitches[i].end(), 0);
		if (!infile[i].isData()) {
			continue;
		}
		for (int j=0; j<infile[i].getFieldCount(); j++) {
			HTp token = infile.token(i, j);
			if (!token->isKern()) {
				continue;
			}
			int sign = 1;
			HTp resolve = NULL;
			if (token->isNullToken()) {
				resolve = token->resolveNullToken();
				// Negative pitch value is a sustained note:
				sign = -1;

			} else {
				resolve = token;
			}
			if (resolve == NULL) {
				continue;
			}
			if (resolve->isRest()) {
				continue;
			}

			int pitch = Convert::kernToBase7(resolve);
			pitch *= sign;
			m_pitches.at(i).at(j) = pitch;
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::getPairIndex -- Return the index for the interval pairing
//      info stored in m_intervals for this particular pair of voices (array index
//      add the token level).
//

int Tool_autocadence::getPairIndex(HTp lowerExInterp, HTp upperExInterp) {
	int count = -1;
	HTp current = lowerExInterp->getNextFieldToken();
	while (current) {
		if (*current == "**kern") {
			count++;
		}
		if (current == upperExInterp) {
			break;
		}
		current = current->getNextFieldToken();
	}
	return count;
}



//////////////////////////////
//
// Tool_autocadence::generateCounterpointStrings -- Calculate individual
//    counterpoint intervals strings for a pair of voices.
//
//

void Tool_autocadence::generateCounterpointStrings(vector<HTp>& kspines, int vindexL, int vindexU) {
	// cerr << "Creating counterpoint strings for " << vindexL << " and " << vindexU << endl;

	HTp partLstart = kspines.at(vindexL);
	HTp partUstart = kspines.at(vindexU);

	vector<vector<HTp>> pairings(2);
	pairings[0].reserve(10000);
	pairings[1].reserve(10000);
	fillNotes(pairings[0], partLstart);
	fillNotes(pairings[1], partUstart);

	if (pairings[0].size() != pairings[1].size()) {
		cerr << "Error: length of each note sequence is not equal: "
		     << pairings[0].size() << " compared to " << pairings[1].size() << endl;
		return;
	}

	// Keep slices with a note attack in either voice, a rest onset in either
	// voice (so a rest against a sustained/tied note is not skipped), or where
	// both voices move to a closing rest.  Double-sustains (no new attack and
	// no rest onset) are skipped.
	vector<vector<HTp>> newpairings(2);
	newpairings[0].reserve(10000);
	newpairings[1].reserve(10000);
	for (int i=0; i<(int)pairings[0].size(); i++) {
		if (pairings[0][i]->isNullToken() && pairings[1][i]->isNullToken()) {
			continue;
		}
		bool attackQ = pairings[0][i]->isNoteAttack() ||
				pairings[1][i]->isNoteAttack();
		bool restOnsetQ = (!pairings[0][i]->isNullToken() && pairings[0][i]->isRest()) ||
				(!pairings[1][i]->isNullToken() && pairings[1][i]->isRest());
		bool closingRestQ = pairings[0][i]->isRest() &&
				pairings[1][i]->isRest() &&
				pairings[0][i]->getValueBool("auto", "closingRest") &&
				pairings[1][i]->getValueBool("auto", "closingRest");
		if (!attackQ && !restOnsetQ && !closingRestQ) {
			// Skip slices where both voices sustain without a new attack or rest.
			continue;
		}
		//if (pairings[0][i]->isRest() || pairings[1][i]->isRest()) {
		//	continue;
		//}
		newpairings[0].push_back(pairings[0][i]);
		newpairings[1].push_back(pairings[1][i]);
	}

	int track = partLstart->getTrack();
	int voiceIndex = m_trackToVoiceIndex.at(track);
	int pairIndex = getPairIndex(kspines.at(vindexL), kspines.at(vindexU));

	for (int i=0; i<(int)newpairings[0].size(); i++) {
		string entry = generateCounterpointString(newpairings, i);

		int lineIndex = newpairings[0][i]->getLineIndex();

		std::get<0>(m_intervals.at(lineIndex).at(voiceIndex).at(pairIndex)) = entry;
		std::get<1>(m_intervals.at(lineIndex).at(voiceIndex).at(pairIndex)) = newpairings[0].at(i);
		std::get<2>(m_intervals.at(lineIndex).at(voiceIndex).at(pairIndex)) = newpairings[1].at(i);
	}

}



//////////////////////////////
//
// Tool_autocadence::generateCounterpointString -- Generate the counterpoint interval string
// between a pair of voices in the form: hint{low4th}_mintL:mintU.
//

string Tool_autocadence::generateCounterpointString(vector<vector<HTp>>& pairings, int index) {
	HTp lower = pairings[0][index];
	HTp upper = pairings[1][index];

	// Get pitches of the current pair of notes in the parts:
	int lineIndex   = lower->getLineIndex();
	int fieldIndexL = lower->getFieldIndex();
	int fieldIndexU = upper->getFieldIndex();
	int b7L = m_pitches.at(lineIndex).at(fieldIndexL);
	int b7U = m_pitches.at(lineIndex).at(fieldIndexU);

	// Get pitches for the next pair of notes in the two parts:
	int b7Ln = 0;
	int b7Un = 0;
	if (index < (int)pairings[0].size() - 1) {
		HTp lowern = pairings[0][index+1];
		HTp uppern = pairings[1][index+1];
		int nlineIndex   = lowern->getLineIndex();
		int nfieldIndexL = lowern->getFieldIndex();
		int nfieldIndexU = uppern->getFieldIndex();
		b7Ln = std::abs(m_pitches.at(nlineIndex).at(nfieldIndexL));
		b7Un = std::abs(m_pitches.at(nlineIndex).at(nfieldIndexU));
	}

	// Determine if there is a fourth above the lowest sounding note
	// for the current pair of voices (either member of the pair may be
	// the fourth above the bass; when voices are crossed the lower staff
	// can hold that fourth while the upper staff holds the bass).
	int lowU = 0;
	int lowL = 0;
	int lowest = m_lowestPitch.at(lineIndex);
	if (lowest == 0) {
		// do nothing
	} else {
		if (b7U != 0) {
			lowU = getDiatonicInterval(lowest, b7U);
		}
		if (b7L != 0) {
			lowL = getDiatonicInterval(lowest, b7L);
		}
	}
	string dissonant4;
	if ((lowU == 4) || (lowL == 4)) {
		dissonant4 = "D";
	}

	string mintL = "R";
	string mintU = "R";

	string hint  = getDiatonicIntervalString(b7L, b7U);
	if (index < (int)pairings[0].size() - 1){
		mintL = getDiatonicIntervalString(b7L, b7Ln);
		mintU = getDiatonicIntervalString(b7U, b7Un);
	}

	if ((mintL == "R") || (mintU == "R")) {
		dissonant4 = "";
	}

	if (!m_lowestQ) {
		// Use suspension information instead of lowest note to label dissonance.
		string dissL = lower->getValue("auto", "dissonance");
		string dissU = upper->getValue("auto", "dissonance");
		if (!dissU.empty()) {
			if ((dissU.find("s") != string::npos) || (dissU.find("S") != string::npos)) {
				dissU = "s";
			}
		}
		if (!dissL.empty()) {
			if ((dissL.find("g") != string::npos) || (dissL.find("G") != string::npos)) {
				dissL = "g";
			}
		}

		if ((dissU == "s") && (dissL == "g")) {
			dissonant4 = "D";
		} else if ((dissU == "g") && (dissL == "s")) {
			dissonant4 = "D";
		} else {
			dissonant4 = "";
		}
	}

	string output = hint;
	// Mark dissonant fourths for both uncrossed (4) and crossed (-4) pairs.
	if ((hint == "4") || (hint == "-4")) {
		output += dissonant4;
	}
	output += "_";
	output += mintL;
	output += ":";
	output += mintU;

	return output;
}



//////////////////////////////
//
// Tool_autocadence::getDiatonicIntervalString --
//    lower is the lower staff note, or the first note in a melodic sequence.
//    Both numbers are diagonic pitch numbers (28 = middle C).
//

string Tool_autocadence::getDiatonicIntervalString(int lower, int upper) {
	if ((lower == 0) || (upper == 0)) {
		return "R";
	} else {
		int interval = getDiatonicInterval(lower, upper);
		return to_string(interval);
	}
}



//////////////////////////////
//
// Tool_autocadence::getDiatonicInterval -- A negative pitch number means sustained note.
//     upper = pitch from higher staff
//     lower = pitch from lower staff
//     Or for melodic calculations:
//         lower = first pitch (or rest)
//         upper = second pitch (or rest)
//

int Tool_autocadence::getDiatonicInterval(int lower, int upper) {
	int interval = abs(upper) - abs(lower);
	if (interval > 7) {
		interval = interval % 7;
		if (interval == 0) {
			interval = 8;
		} else {
			interval++;
		}
	} else if (interval < 0) {
		interval = -interval % 7;
		if (interval == 0) {
			interval = -8;
		} else {
			interval = -interval -1;
		}
	} else {
		interval++;
	}
	return interval;
}



//////////////////////////////
//
// Tool_autocadence::fillNotes --
//

void Tool_autocadence::fillNotes(vector<HTp>& voice, HTp exinterp) {
	HTp current = exinterp->getNextToken();
	while (current) {
		if (current->isData()) {
			voice.push_back(current);
		}
		current = current->getNextToken();
	}
}



//////////////////////////////
//
// Tool_autocadence::prepareCadenceDefinitions --
//

void Tool_autocadence::prepareCadenceDefinitions(void) {
	static const char* const definitions[][4] = {

	// /* Index */                 LowerCVF, UpperCVF, Name, Regex
	// /*   0 */ {"", "",		"__1",	R"(^7_1:-2, 6_R:-2, R_)"},
	// /*   1 */ {"", "",		"__2",	R"(^2_1:-2, (?:1|8)_-3:2, 4D?_)"},
	// /*   2 */ {"", "",		"__3",	R"(^4D_1:-2, 3_1:-2, 2_1:2, 3_-3:2, 6_)"},
	// /*   3 */ {"", "",		"__4",	R"(^7_1:-2, 6_-2:2, 8_)"},

	
	
	/*   4 */ {"", "",		"__1",	R"(^2_-2:1, 3_-2:1, 4_-3:-3, 4_)"},
	/* 105 */ {"", "",		"__2",	R"(^2_-2:1, 3_-2:1, 4_5:1, 7_)"},
	/* 105 */ {"", "",		"__3",	R"(^2_-2:1, 3_-2:1, 4_-2:1, 5_2:1, 4_)"},
	/* 124 */ {"y", "T",	"yT2",	R"(^2_-2:1, 3_1:-5, -3_R:4, R_)"},  // keep high to disambiguate
	/*   4 */ {"A", "T",	"AT1",	R"(^-4D_-2:1, -3_-2:1, -2_2:1, -3_2:-2, -5_)"},
	/*   5 */ {"A", "T",	"AT2",	R"(^-4D_-2:1, -3_-2:1, -2_3:-2, -5_)"},
	/*   6 */ {"A", "T",	"AT3",	R"(^-4D_-2:1, -3_1:1, -3_-2:1, -2_3:-2, -5_)"},
	/*   7 */ {"A", "T",	"AT4",	R"(^-4D_-2:1, -3_2:-2, -5_)"},
	/*   8 */ {"B", "C", 	"BC1",  R"(^4D_1:-2, 3_1:-2, 2_1:2, 3_(?:4|-5):2, (?:1|8)_)"},
	/*   9 */ {"B", "C",	"BC2",	R"(^4D_1:-2, 3_1:-2, 2_1:2, 3_1:1, 3_-5:2, 8_)"},
	/*  10 */ {"B", "C",	"BC3",	R"(^4D_1:-2, 3_(?:4|-5):2, (?:8|1)_)"},
	/*  11 */ {"B", "C",	"BC4",	R"(^4D_1:-2, 3_1:-2, 2_-5:3, 8_)"},
	/*  13 */ {"B", "C",	"BC5",	R"(^4D_1:-2, 3_R:1, R_R:-2, 2_1:2, 3_(?:4|-5):2, 8_)"},
	// /*  13 */ {"B", "C",	"BC5",	R"(^4D_1:-2, 3_R:1, R_R:-2, 2_1:2, 3_4:2, 8_)"},
	/*  13 */ {"B", "C",	"BC6",	R"(^4D_1:-2, 3_1:1, 3_(?:4|-5):2, 8_)"},
	/*  14 */ {"B", "C",	"BC7",	R"(^4D_1:-2, 3_1:1, 3_1:-2, 2_-5:3, 8_)"},
	/*  15 */ {"B", "C",	"BC8",	R"(^4D_1:-2, 3_1:1, 3_1:-2, 2_1:2, 3_-5:2, 8_)"},
	/*  17 */ {"B", "C",	"BC10",	R"(^4D_1:-2, 3_(?:4|-5):2, (?:1|8)_)"},
	/*  18 */ {"B", "C",	"BC11",	R"(^4D_1:-2, 3_(?:4|-5):2, (?:1|8)_)"},
	/*  19 */ {"B", "c",	"Bc1",	R"(^4D_1:-2, 3_(?:4|-5):(?:4|-5), 3_)"},
	/* 123 */ {"B", "c",	"Bc2",	R"(^4D_1:-2, 3_(?:4|-5):-2, 6_)"},
	/* 123 */ {"B", "c",	"Bc3",	R"(^4D_1:-2, 3_(?:4|-5):1, 7_)"},
	/* 123 */ {"B", "c",	"Bc4",	R"(^4D_1:-2, 3_(?:4|-5):-3, 5_)"},
	/* 123 */ {"B", "c",	"Bc5",	R"(^4D_1:-2, 3_1:-2, 2_1:2, 3_1:-3, (?:1|8)_1:4, 4_1:-2, 3_1:1, 3_(?:4|-5):-3, 5_)"},
	/* 123 */ {"B", "c",	"Bc6",	R"(^4D_1:-2, 3_1:-2, 2_1:2, 3_(?:4|-5):-3, 5_)"},
	/*  10 */ {"B", "y",	"By1",	R"(^4D_1:-2, 3_(?:4|-5):R, R_)"},
	/*  20 */ {"C", "B",	"CB1",	R"(^-4D_-2:1, -3_-2:1, -2_2:1, -3_2:(?:-5|4), -8_)"},
	/*  21 */ {"C", "B",	"CB2",	R"(^-4D_-2:1, -3_-2:1, -2_2:1, -3_2:4, (?:1|-8)_)"},
	/*  22 */ {"C", "B",	"CB3",	R"(^-4D_-2:1, -3_-2:1, -2_3:-5, -8_)"},
	/*  23 */ {"C", "B",	"CB4",	R"(^-4D_-2:1, -3_-2:1, -2_3:4, (?:1|-8)_)"},
	/*  24 */ {"C", "B",	"CB5",	R"(^-4D_-2:1, -3_1:1, -3_-2:1, -2_3:-5, -8_)"},
	/*  25 */ {"C", "B",	"CB6",	R"(^-4D_-2:1, -3_1:1, -3_-2:1, -2_3:4, (?:1|-8)_)"},
	/*  26 */ {"C", "B",	"CB7",	R"(^-4D_-2:1, -3_2:-5, -8_)"},
	/*  27 */ {"C", "B",	"CB8",	R"(^-4D_-2:1, -3_2:4, -8_)"},
	/*  28 */ {"C", "B",	"CB9",	R"(^-4D_-2:1, -3_2:4, 1_)"},
	/*  29 */ {"C", "Q",	"CQ1",	R"(^2_-2:1, 3_2:(?:-5|4), 5_)"},
	/*  29 */ {"C", "Q",	"CQ2",	R"(^2_-2:1, 3_-2:1, 4_2:1, 3_2:(?:-5|4), 5_)"},
	/*  30 */ {"C", "T",	"CT1",	R"(^-7_-2:1, -6_-2:1, -5_2:1, -6_2:-2, -8_)"},
	/*  31 */ {"C", "T",	"CT2",	R"(^-7_-2:1, -6_-2:1, -5_3:-2, -8_)"},
	/*  32 */ {"C", "T",	"CT3",	R"(^-7_-2:1, -6_1:1, -6_-2:1, -5_3:-2, -8_)"},
	/*  33 */ {"C", "T",	"CT4",	R"(^-7_-2:1, -6_2:-2, -8_)"},
	/*  41 */ {"C", "T",	"CT5",	R"(^-7_-2:1, -6_1:1, -6_1:1, -6_2:-2, -8_)"},
	/*  34 */ {"C", "T",	"CT6",	R"(^2_-2:1, 3_-2:1, 4D?_2:1, 3_2:-2, (?:1|8)_)"},
	/*  35 */ {"C", "T",	"CT7",	R"(^2_-2:1, 3_-2:1, 4D?_3:-2, (?:1|8)_)"},
	/*  36 */ {"C", "T",	"CT8",	R"(^2_-2:1, 3_1:1, 3_-2:1, 4D?_2:1, 3_2:-2, (?:1|8)_)"},
	/*  37 */ {"C", "T",	"CT9",	R"(^2_-2:1, 3_1:1, 3_-2:1, 4D?_3:-2, (?:1|8)_)"},
	/*  38 */ {"C", "T",	"CT10",	R"(^2_-2:1, 3_1:1, 3_2:-2, (?:1|8)_)"},
	/*  39 */ {"C", "T",	"CT11",	R"(^2_-2:1, 3_2:-2, (?:1|8)_)"},
	/*  40 */ {"C", "T",	"CT12",	R"(^2_-2:1, 3_2:-2, (?:1|8)_)"},
	/*  40 */ {"C", "T",	"CT13",	R"(^2_1:1, 2_-2:1, 3_2:-2, (?:1|8)_)"},
	/*  41 */ {"C", "T",	"CT14",	R"(^-7_-2:1, -6_-2:1, -5_2:1, -6_1:1, -6_2:-2, -8_)"},
	//	/*  41 */ {"C", "T",	"CT11",	R"(^2_-2:1, 3_2:-2, (?:1|8)_)"},
	/*  42 */ {"C", "t",	"Ct1",	R"(^2_-2:1, 3_-2:1, 4D?_2:1, 3_1:1, 3_2:2, 3_)"},
	/*  43 */ {"C", "t",	"Ct2",	R"(^2_-2:1, 3_1:1, 3_-2:1, 4D?_2:1, 3_2:2, 3_)"},
	/*  44 */ {"C", "t",	"Ct3",	R"(^2_-2:1, 3_2:2, 3_)"},
	/*  45 */ {"C", "t",	"Ct4",	R"(^2_-2:1, 3_2:2, 3_)"},
	/*  42 */ {"C", "t",	"Ct5",	R"(^2_-2:1, 3_-2:1, 4D?_2:1, 3_2:2, 3_)"},
	/*  41 */ {"C", "t",	"Ct6",	R"(^2_-2:1, 3_1:1, 3_1:1, 3_2:2, 3_)"},
	/*  41 */ {"C", "t",	"Ct7",	R"(^2_-2:1, 3_1:1, 3_2:2, 3_)"},
	/*  41 */ {"C", "t",	"Ct8",	R"(^2_-2:1, 3_2:-4, -3_)"},
	/* 105 */ {"C", "t",	"Ct9",	R"(^2_-2:1, 3_-2:2, 5_1:2, 6_2:2, 6_2:-3, 3_)"},
	/*  44 */ {"C", "t",	"Ct10",	R"(^2_-2:1, 3_1:-2, 2_1:2, 3_2:2, 3_)"},
	/*  46 */ {"C", "u",	"Cu1",	R"(^-4D_-2:1, -3_-2:1, -2_2:1, -3_2:-3, -6_)"},
	/*  47 */ {"C", "u",	"Cu2",	R"(^-4D_-2:1, -3_-2:1, -2_3:-3, -6_)"},
	/*  48 */ {"C", "u",	"Cu3",	R"(^-4D_-2:1, -3_1:1, -3_-2:1, -2_3:-3, -6_)"},
	/*  49 */ {"C", "u",	"Cu4",	R"(^-4D_-2:1, -3_2:-3, -6_)"},
	/*  41 */ {"C", "x",	"Cx1",	R"(^2_-2:1, 3_-2:1, 4_2:-5, -3_2:R, R_)"},
	/*  50 */ {"C", "z",	"Cz1",	R"(^2_-2:1, 3_2:R, R_)"},
	/*  50 */ {"C", "z",	"Cz2",	R"(^2_-2:1, 3_1:1, 3_2:R, R_)"},
	/*  51 */ {"L", "C",	"LC1",	R"(^4D_1:-2, 3_1:-2, 2_1:2, 3_8:2, (?:4|-5)_)"},
	/*  52 */ {"L", "C",	"LC2",	R"(^4D_1:-2, 3_1:-2, 2_8:3, (?:4|-5)_)"},
	/*  53 */ {"L", "C",	"LC3",	R"(^4D_1:-2, 3_1:1, 3_1:-2, 2_1:2, 3_8:2, (?:4|-5)_)"},
	/*  54 */ {"L", "C",	"LC4",	R"(^4D_1:-2, 3_1:1, 3_1:-2, 2_8:3, (?:4|-5)_)"},
	/*  55 */ {"L", "C",	"LC5",	R"(^4D_1:-2, 3_1:1, 3_8:2, (?:4|-5)_)"},
	/*  56 */ {"L", "C",	"LC6",	R"(^4D_1:-2, 3_8:2, (?:4|-5)_)"},
	/*  57 */ {"P", "C",	"PC1",	R"(^2_1:-2, 1_-4:2, 5_)"},
	/*  58 */ {"P", "C",	"PC2",	R"(^2_1:-2, 8_(?:5|-4):2, 5_)"},
	/*  59 */ {"P", "C",	"PC3",	R"(^2_1:-2, 8_1:1, 8_(?:5|-4):2, 5_)"},
	/*  59 */ {"P", "C",	"PC4",	R"(^2_1:-2, 8_1:-2, 7_1:2, 8_(?:5|-4):2, 5_)"},
	/*  59 */ {"P", "c",	"Pc1",	R"(^2_1:-2, 8_(?:5|-4):1, 4D_)"},
	/*  59 */ {"P", "c",	"Pc2",	R"(^2_1:-2, 8_1:1, 8_(?:5|-4):1, 4D_)"},
	/*  60 */ {"Q", "C",	"QC1",	R"(^-2_1:-2, -3_-5:2, 4D?_)"},
	/*  61 */ {"Q", "C",	"QC2",	R"(^-2_1:-2, -3_4:2, -5_)"},
	/*  62 */ {"Q", "C",	"QC3",	R"(^7_1:-2, 6_(?:-5|4):2, 4D?_)"},
	/*  63 */ {"Q", "C",	"QC4",	R"(^7_1:-2, 6_1:1, 6_(?:-5|4):2, 4D?_)"},
	/*  62 */ {"Q", "c",	"QC5",	R"(^7_1:-2, 6_(?:-5|4):4, 6_)"},
	/* 133 */ {"Q", "y",	"Qy1",	R"(^7_1:-2, 6_(?:-5|4):R, R_)"},
	/*  64 */ {"S", "C",	"SC1",	R"(^2_1:-2, (?:1|8)_-3:2, 4D?_)"},
	/*  65 */ {"S", "C",	"SC2",	R"(^2_1:-2, (?:1|8)_1:1, (?:1|8)_-3:2, 4D?_)"},
	/*  66 */ {"T", "A",	"TA1",	R"(^4D_1:-2, 3_-2:2, 5_)"},
	/*  69 */ {"T", "A",	"TA2",	R"(^4D_1:-2, 3_1:-2, 2_-2:3, 5_)"},
	/*  70 */ {"T", "A",	"TA3",	R"(^4D_1:-2, 3_1:-2, 2_1:2, 3_-2:2, 5_)"},
	/*  71 */ {"T", "A",	"TA4",	R"(^4D_1:-2, 3_1:-2, 2_1:2, 3_1:1, 3_-2:2, 5_)"},
	/*  72 */ {"T", "A",	"TA5",	R"(^4D_1:-2, 3_1:1, 3_1:-2, 2_-2:3, 5_)"},
	/*  73 */ {"T", "C",	"TC1",	R"(^7_1:-2, 6_-2:2, 8_)"},
	/*  74 */ {"T", "C",	"TC2",	R"(^7_1:-2, 6_1:-2, 5_-2:3, 8_)"},
	/*  75 */ {"T", "C",	"TC3",	R"(^7_1:-2, 6_1:-2, 5_1:2, 6_-2:2, 8_)"},
	/*  76 */ {"T", "C",	"TC4",	R"(^7_1:-2, 6_1:-2, 5_1:2, 6_1:1, 6_-2:2, 8_)"},
	/*  77 */ {"T", "C",	"TC5",	R"(^7_1:-2, 6_1:1, 6_-2:2, 8_)"},
	/*  78 */ {"T", "C",	"TC6",	R"(^7_1:-2, 6_1:1, 6_1:-2, 5_-2:3, 8_)"},
	/*  79 */ {"T", "C",	"TC7",	R"(^7_1:-2, 6_1:1, 6_1:-2, 5_1:2, 6_-2:2, 8_)"},
	/*  80 */ {"T", "C",	"TC8",	R"(^7_1:-2, 6_1:2, 7_1:-2, 6_1:-2, 5_-2:3, 8_)"},
	/*  81 */ {"T", "C",	"TC9",	R"(^7_1:-2, 6_1:2, 7_1:2, 8_1:-3, 6_-2:2, 8_)"},
	/*  82 */ {"T", "C",	"TC10",	R"(^7_1:-2, 6_1:2, 7_1:2, 8_1:-3, 6_1:-2, 5_-2:3, 8_)"},
	/*  83 */ {"T", "C",	"TC11",	R"(^7_1:-2, 6_1:3, 8_1:-3, 6_-2:2, 8_)"},
	/*  84 */ {"T", "C",	"TC12",	R"(^7_1:-3, 5_1:2, 6_-2:2, 8_)"},
	/*  85 */ {"T", "C",	"TC13",	R"(^7_1:2, 8_1:-3, 6_-2:2, 8_)"},
	/*  86 */ {"T", "C",	"TC14",	R"(^7_1:2, 8_1:-3, 6_1:-2, 5_-2:3, 8_)"},
	/*  87 */ {"T", "C",	"TC15",	R"(^7_1:2, 8_1:-3, 6_1:1, 6_-2:2, 8_)"},
	/*  88 */ {"T", "C",	"TC16",	R"(^-2_1:-2, -3_-2:2, (?:1|-8)_)"},
	/*  89 */ {"T", "C",	"TC17",	R"(^-2_1:-2, -3_1:-2, -4D?_-2:3, (?:1|-8)_)"},
	/*  90 */ {"T", "C",	"TC18",	R"(^-2_1:-2, -3_1:-2, -4D?_1:2, -3_-2:2, (?:1|-8)_)"},
	/*  91 */ {"T", "C",	"TC19",	R"(^-2_1:-2, -3_1:1, -3_1:-2, -4D?_-2:3, (?:1|-8)_)"},
	/*  88 */ {"T", "C",	"TC20",	R"(^-2_1:-2, -3_1:1, -3_-2:2, (?:1|-8)_)"},
	/*  92 */ {"T", "C",	"TC21",	R"(^7_1:-2, 6_-2:2, 8_)"},
	/*  93 */ {"T", "C",	"TC22",	R"(^7_1:-2, 6_-2:2, 8_)"},
	/*  95 */ {"T", "C",	"TC23",	R"(^7_1:-2, 6_-2:-2, 6_2:2, 6_-2:2, 8_)"},
	/*  94 */ {"T", "a",	"Ta1",	R"(^4D_1:-2, 3_-2:-2, 3_)"},
	/*  94 */ {"T", "a",	"Ta2",	R"(^4D_1:-2, 3_-2:1, 4D_)"},
	/*  94 */ {"", "",		"_Ta3",	R"(^4D_1:-2, 3_1:1, 3_-2:-2, 3_-2:-2, 3_-2:2, 5_)"},
	/*  94 */ {"T", "a",	"Ta3",	R"(^4D_1:-2, 3_1:1, 3_-2:-2, 3_)"},
	/* 111 */ {"T", "a",	"Ta4",	R"(^4D_1:-2, 3_1:-2, 2_1:2, 3_-2:-2, 3_)"},
	/* 102 */ {"T", "a",	"Ta5",	R"(^4D_1:-2, 3_1:1, 3_-2:1, 4D_)"},
	/* 102 */ {"T", "a",	"Ta6",	R"(^4D_1:1, 4_1:-2, 3_-2:-2, 3_)"},
	/*  95 */ {"T", "c",	"Tc1",	R"(^7_1:-2, 6_-2:4, 3_)"},
	/*  95 */ {"T", "c",	"Tc2",	R"(^7_1:-2, 6_-2:1, 7_-2:1, 8_2:1, 7_)"},
	/*  95 */ {"T", "c",	"Tc3",	R"(^7_1:-2, 6_-2:-2, 6_-2:-2, 6_2:2, 6_)"},
	/*  95 */ {"T", "c",	"Tc4",	R"(^7_1:-2, 6_-2:-2, 6_)"},
	/*  95 */ {"T", "c",	"Tc5",	R"(^-2_1:-2, -3_1:1, -3_-2:1, -2_)"},
	/*  95 */ {"T", "c",	"Tc6",	R"(^-2_1:1, -2_1:-2, -3_-2:-2, -3_)"},
	/*  95 */ {"T", "c",	"Tc7",	R"(^7_1:-2, 6_1:-2, 5_1:-2, 4_1:-2, 3_-2:2, 5_)"},
	/*  95 */ {"T", "c",	"Tc8",	R"(^7_1:-2, 6_1:1, 6_-2:1, 7_-2:1, 8_2:1, 7_)"},
	/*  95 */ {"T", "c",	"Tc9",	R"(^7_1:-2, 6_1:1, 6_-2:1, 7_)"},
	/*  95 */ {"T", "c",	"Tc10",	R"(^-2_1:-2, -3_-2:1, -2_-2:1, 1_2:1, -2_)"},
	/*  95 */ {"T", "c",	"Tc11",	R"(^7_1:-2, 6_1:1, 6_-2:-2, 6_)"},
	/* 111 */ {"T", "c",	"Tc12",	R"(^7_1:-2, 6_2:1, 5_-3:1, 7_)"},
	/*  95 */ {"T", "c",	"Tc13",	R"(^-2_1:-2, -3_-2:1, -2_)"},
	/*  95 */ {"T", "c",	"Tc14",	R"(^7_1:-2, 6_-2:1, 7_)"},
	/*  96 */ {"T", "y",	"Ty1",	R"(^7_1:-2, 6_-2:R, R_)"},
	/*  97 */ {"b", "C",	"bC1",	R"(^4D_1:-2, 3_1:-2, 2_1:2, 3_2:2, 3_)"},
	/*  98 */ {"b", "C",	"bC2",	R"(^4D_1:-2, 3_1:-2, 2_2:2, 3_)"},
	/*  99 */ {"b", "C",	"bC3",	R"(^4D_1:-2, 3_1:1, 3_1:-2, 2_2:2, 3_)"},
	/* 100 */ {"b", "C",	"bC4",	R"(^4D_1:-2, 3_1:1, 3_2:2, 3_)"},
	/* 101 */ {"b", "C",	"bC5",	R"(^4D_1:-2, 3_1:2, 4D_1:2, 5_1:-3, 3_2:2, 3_)"},
	/* 102 */ {"b", "C",	"bC6",	R"(^4D_1:-2, 3_2:2, 3_)"},
	/* 102 */ {"b", "c",	"bc1",	R"(^4D_1:-2, 3_2:-2, (?:8|1)_)"},
	/* 102 */ {"b", "c",	"bc3",	R"(^4D_1:-2, 3_-3:1, 5_2:1, 4D_)"},
	/* 102 */ {"b", "c",	"bc4",	R"(^4D_1:-2, 3_-4:3, 8_2:1, 7_)"},
	/* 102 */ {"b", "y",	"by1",	R"(^4D_1:-2, 3_2:R, R_)"},
	/* 102 */ {"b", "y",	"by2",	R"(^4D_1:-2, 3_1:1, 3_2:R, R_)"},
	/* 103 */ {"c", "B",	"cB1",	R"(^-4D_-2:1, -3_(?:4|-5):4, -3_)"},
	/* 104 */ {"c", "B",	"cB2",	R"(^-4D_-2:1, -3_-2:(?:4|-5), (?:-6|3)_)"},
	/* 104 */ {"c", "Q",	"cQ1",	R"(^2_-2:1, 3_1:-5, -3_-2:4, 3_)"},
	/* 104 */ {"c", "Q",	"cQ2",	R"(^2_-2:1, 3_1:-5, -3_)"},
	/* 105 */ {"c", "T",	"cT1",	R"(^2_-2:1, 3_-2:-2, 3_)"},
	/* 106 */ {"c", "T",	"cT2",	R"(^7_1:-2, 6_-2:4, 3_)"},
	/* 105 */ {"c", "T",	"cT3",	R"(^2_-2:1, 3_1:-2, 2_1:-2, 1_1:2, 2_)"},
	/* 105 */ {"c", "T",	"cT4",	R"(^2_1:1, 2_-2:1, 3_1:1, 3_1:-2, 2_)"},
	/* 105 */ {"c", "T",	"cT5",	R"(^2_-2:1, 3_1:1, 3_1:-2, 2_1:-2, 1_-2:2, 3_)"},
	/* 105 */ {"c", "T",	"cT6",	R"(^2_-2:1, 3_1:1, 3_-2:-2, 3_)"},
	/* 105 */ {"c", "T",	"cT7",	R"(^2_-2:1, 3_4:-2, -3_)"},
	/* 105 */ {"c", "T",	"cT8",	R"(^2_-2:1, 3_1:-2, 2_)"},
	/* 105 */ {"c", "T",	"cT9",	R"(^2_-2:1, 3_1:1, 3_1:-2, 2_)"},
	/* 123 */ {"c", "T",	"cT10",	R"(^2_-2:1, 3_-2:1, 4_2:1, 3_-3:-2, 4_)"},
	/* 105 */ {"c", "T",	"cT11",	R"(^2_-2:1, 3_-2:1, 4_-2:1, 5_2:-2, 3_)"},
	/* 105 */ {"c", "t",	"ct1",	R"(^2_-2:1, 3_-2:1, 4_(?!2:1))"},  // needs negative look-ahead for disambiguation
	/* 105 */ {"c", "t",	"ct2",	R"(^2_-2:1, 3_-2:2, 5_)"},
	/* 105 */ {"c", "t",	"ct3",	R"(^2_-2:1, 3_1:2, 4_-2:2, 6_)"},
	/* 105 */ {"c", "t",	"ct4",	R"(^2_-2:1, 3_3:3, 3_1:-2, 2_)"},
	/* 105 */ {"c", "t",	"ct5",	R"(^2_-2:1, 3_1:2, 4D_)"},
	/*  41 */ {"c", "t",	"ct6",	R"(^2_-2:1, 3_1:1, 3_1:-2, 2_1:-2, 1_1:2, 2_)"},
	/* 105 */ {"c", "t",	"ct7",	R"(^2_-2:1, 3_4:1, -2_)"},
	/* 169 */ {"c", "t",	"ct8",	R"(^2_-2:1, 3_-2:3, 6_)"},
	/*  41 */ {"c", "u",	"cu1",	R"(^-4_-2:1, -3_1:-3, -5_)"},
	/*  41 */ {"c", "z",	"cz1",	R"(^2_-2:1, 3_4:R, R_)"},
	/* 107 */ {"p", "C",	"pC1",	R"(^7_1:-2, 6_(?:5|-4):2, 3_)"},  // TODO: should "p" exist?
	// /* 108 */ {"s", "",		"s_1",	R"(^2_1:-2, 8_-2:2, 3_)"},
	/* 109 */ {"t", "C",	"tC1",	R"(^-2_1:-2, -3_1:-2, -4D?_1:2, -3_2:2, -3_)"},
	/* 110 */ {"t", "C",	"tC2",	R"(^-2_1:-2, -3_2:2, -3_)"},
	/* 111 */ {"t", "C",	"tC3",	R"(^7_1:-2, 6_1:1, 6_1:-2, 5_1:2, 6_2:2, 6_)"},
	/* 112 */ {"t", "C",	"tC4",	R"(^7_1:-2, 6_2:2, 6_)"},
	/* 110 */ {"t", "C",	"tC5",	R"(^-2_1:-2, -3_1:1, -3_2:2, -3_)"},
	/* 112 */ {"t", "C",	"tC6",	R"(^7_1:-2, 6_1:-2, 5_1:2, 6_2:2, 6_)"},
	/* 111 */ {"t", "c",	"tc1",	R"(^7_1:-2, 6_-3:1, 8_2:1, 7_)"},
	/* 111 */ {"t", "c",	"tc2",	R"(^7_1:-2, 6_3:1, 4D_)"},
	/* 111 */ {"t", "c",	"tc3",	R"(^7_1:-2, 6_1:1, 6_2:1, 5_2:-2, 3_)"},
	/* 111 */ {"t", "c",	"tc4",	R"(^7_1:-2, 6_2:1, 5_2:1, 4D_)"},
	/* 111 */ {"t", "y",	"ty5",	R"(^7_1:-2, 6_2:1, 5_2:R, R_)"},
	/* 111 */ {"t", "c",	"tc6",	R"(^7_2:-2, 5_-3:1, 7_)"},
	/* 111 */ {"t", "c",	"tc7",	R"(^7_1:-2, 6_2:1, 5_2:-2, 3_)"},  // TODO: reconsider disambiguation -> Trm0059c m. 40
	/* 111 */ {"t", "c",	"tc8",	R"(^7_1:-2, 6_2:1, 5_)"},
	/* 111 */ {"t", "c",	"tc9",	R"(^7_1:-2, 6_1:1, 6_2:1, 5_2:-2, 3_)"},
	/* 111 */ {"t", "c",	"tc9",	R"(^7_1:-2, 6_1:1, 6_2:1, 5_2:1, 4D_)"},
	/* 113 */ {"u", "C",	"uC1",	R"(^4D_1:-2, 3_-2:1, 4D_-2:2, 6_)"},
	/* 114 */ {"u", "C",	"uC2",	R"(^4D_1:-2, 3_-3:2, 6_)"},
	/* 115 */ {"u", "C",	"uC3",	R"(^4D_1:-2, 3_1:-2, 2_-3:3, 6_)"},
	/* 116 */ {"u", "C",	"uC4",	R"(^4D_1:-2, 3_1:-2, 2_1:2, 3_-3:2, 6_)"},
	/* 117 */ {"u", "C",	"uC5",	R"(^4D_1:-2, 3_1:1, 3_-3:2, 6_)"},
	/* 118 */ {"u", "C",	"uC6",	R"(^4D_1:-2, 3_1:1, 3_1:-2, 2_-3:3, 6_)"},
	/* 119 */ {"u", "C",	"uC7",	R"(^4D_1:-2, 3_1:1, 3_1:-2, 2_1:2, 3_-3:2, 6_)"},
	/* 119 */ {"u", "c",	"uc1",	R"(^4D_1:-2, 3_1:-2, 2_1:2, 3_-2:1, 4_-2:1, 5_)"},
	/* 119 */ {"u", "c",	"uc2",	R"(^4D_1:-2, 3_-3:1, 5_)"},
	/* 117 */ {"u", "y",	"uy1",	R"(^4D_1:-2, 3_-2:1, 4_-2:R, R_)"},
	/* 117 */ {"u", "y",	"uy2",	R"(^4D_1:-2, 3_-3:R, R_)"},
	/* 120 */ {"x", "C",	"xC1",	R"(^4D_1:-2, 3_R:2, R_)"},
	/* 121 */ {"x", "C",	"xC2",	R"(^4D_1:-2, 3_R:2, R_)"},
	/* 122 */ {"x", "C",	"xC3",	R"(^4D_1:-2, 3_R:2, R_)"},
	/* 120 */ {"x", "C",	"xC4",	R"(^4D_1:-2, 3_1:-2, 2_1:2, 3_R:2, R_)"},
	/* 120 */ {"x", "C",	"xC5",	R"(^4D_1:-2, 3_1:1, 3_R:2, R_)"},
	/* 123 */ {"x", "c",	"xc1",	R"(^4D_1:-2, 3_R:-2, R_)"},
	/* 123 */ {"x", "c",	"xc2",	R"(^4D_1:-2, 3_R:4, R_)"},
	/* 123 */ {"x", "c",	"xc3",	R"(^4D_1:-2, 3_R:1, R_)"},
	/* 123 */ {"x", "c",	"xc4",	R"(^4D_1:-2, 3_1:-2, 2_1:2, 3_R:-3, R_)"},
	/* 123 */ {"x", "y",	"xy1",	R"(^4D_1:-2, 3_R:R, R_)"},
	/* 123 */ {"x", "y",	"xy2",	R"(^4D_R:-2, R_)"},
	/* 124 */ {"y", "T",	"yT1",	R"(^2_-2:1, 3_R:-2, R_)"},
	/* 124 */ {"y", "z",	"yz1",	R"(^2_-2:1, 3_R:R, R_)"},
	/* 124 */ {"y", "Q",	"yQ1",	R"(^2_-2:1, 3_R:-5, R_)"},
	/* 125 */ {"z", "C",	"zC1",	R"(^7_1:-2, 6_1:-2, 5_1:2, 6_R:2, R_)"},
	/* 125 */ {"z", "C",	"zC2",	R"(^7_1:-2, 6_1:1, 6_R:2, R_)"},
	/* 126 */ {"z", "C",	"zC3",	R"(^-2_1:-2, -3_1:1, -3_R:2, R_)"},
	/* 127 */ {"z", "C",	"zC4",	R"(^-2_1:-2, -3_R:2, R_)"},
	/* 128 */ {"z", "C",	"zC5",	R"(^7_1:-2, 6_R:2, R_)"},
	/* 125 */ {"z", "C",	"zC6",	R"(^-2_1:-2, -3_1:-2, -4_1:2, -3_R:2, R_)"},
	/* 125 */ {"z", "C",	"zC7",	R"(^-2_1:-2, -3_1:-2, -4_R:3, R_)"},
	/* 129 */ {"z", "c",	"zc1",	R"(^-2_1:-2, -3_R:-2, R_)"},
	/* 130 */ {"z", "c",	"zc2",	R"(^7_1:-2, 6_R:-2, R_)"},
	/* 131 */ {"z", "y",	"zy1",	R"(^-2_1:-2, -3_1:1, -3_R:R, R_)"},
	/* 132 */ {"z", "y",	"zy2",	R"(^-2_1:-2, -3_R:R, R_)"},
	/* 132 */ {"z", "y",	"zy3",	R"(^7_1:-2, 6_R:R, R_)"},
	/* 133 */ {"t", "y",	"ty1",	R"(^7_1:-2, 6_(?!-2:)-?\d+:R, R_)"},
	/* 133 */ {"t", "y",	"ty2",	R"(^-2_1:-2, -3_2:R, R_)"},
	};

	m_definitions.reserve(std::size(definitions));
	for (const auto& def : definitions) {
		addCadenceDefinition(def[0], def[1], def[2], def[3]);
	}
}   



//////////////////////////////
//
// Tool_autocadence::prepareCadenceLabels --
//  https://github.com/HCDigitalScholarship/intervals/blob/main/crim_intervals/data/cadences/cadenceLabels.csv#L2
//

void Tool_autocadence::prepareCadenceLabels(void) {
	static const char* const labels[][2] = {
	{"Ab",   "Altizans Only"},
	{"AB",   "Reinterpreted"},
	{"Abx",  "Altizans Only"},
	{"ABx",  "Reinterpreted"},
	{"Abxz", "Altizans Only"},
	{"ABxz", "Reinterpreted"},
	{"Abz",  "Altizans Only"},
	{"ABz",  "Reinterpreted"},
	{"ABCT", "Double Leading Tone"},  // TODO: consider "Dual/Double/Twin Patient"
	{"ACT",  "Double Leading Tone"},
	{"ACQT", "Double Leading Tone"},
	{"ACTt", "Double Leading Tone"},
	{"ACTtz","Double Leading Tone"},
	{"ACt",  "Evaded Double Leading Tone"},
	{"ACtz", "Evaded Double Leading Tone"},
	{"Tac",  "Evaded Double Leading Tone"},
	{"ACz",  "Abandoned Double Leading Tone"},
	{"ABT",  "Altizans Only"},
	{"APT",  "Altizans Only"},
	{"AT",   "Altizans Only"},
	{"ATb",  "Altizans Only"},
	{"ATx",  "Altizans Only"},
	{"ATxy", "Altizans Only"},
	{"ATxyz","Altizans Only"},
	{"ATxz", "Altizans Only"},
	{"ATy",  "Altizans Only"},
	{"ATyz", "Altizans Only"},
	{"ATz",  "Altizans Only"},
	{"ATbz", "Altizans Only"},
	{"ABCTz","Authentic"},
	{"BC",   "Authentic"},
	{"BCT",  "Authentic"},
	{"BCTt", "Authentic"},
	{"BCTx", "Authentic"},
	{"BCTtu","Authentic"},
	{"BCTtx","Authentic"},
	{"BCTu", "Authentic"},
	{"BCTz", "Authentic"},
	{"BCt",  "Authentic"},
	{"BCtu", "Authentic"},
	{"BCtz", "Authentic"},
	{"BCu",  "Authentic"},
	{"BCuz", "Authentic"},
	{"BCx",  "Authentic"},
	{"BCxz", "Authentic"},
	{"BCz",  "Authentic"},
	{"BCQ",  "Authentic"},
	{"BCQt", "Authentic"},
	{"BCQu", "Authentic"},
	{"BCb",  "Evaded Authentic"},
	{"BCTb", "Evaded Authentic"},
	{"BTc",  "Evaded Authentic"},
	{"BTcu", "Evaded Authentic"},
	{"Bbc",  "Evaded Authentic"},
	{"Bc",   "Evaded Authentic"},
	{"Bct",  "Evaded Authentic"},
	{"Bcu",  "Evaded Authentic"},
	{"Bcx",  "Evaded Authentic"},
	{"Bcz",  "Evaded Authentic"},
	{"Cbu",  "Evaded Authentic"},
	{"Cbux", "Evaded Authentic"},
	{"Cbx",  "Evaded Authentic"},
	{"Cbz",  "Evaded Authentic"},
	{"CQu",  "Evaded Authentic"},
	{"CQux", "Evaded Authentic"},
	{"CTb",  "Evaded Authentic"},
	{"CTbu", "Evaded Authentic"},
	{"CTbux", "Evaded Authentic"},
	{"CTbx", "Evaded Authentic"},
	{"Cux",  "Evaded Authentic"},
	{"Cuz",  "Evaded Authentic"},
	{"bc",   "Evaded Authentic"},
	{"bcz",  "Evaded Authentic"},
	{"bct",  "Evaded Authentic"},
	{"bcu",  "Evaded Authentic"},
	{"Cb",   "Evaded Authentic"},
	{"Tbc",  "Evaded Authentic"},
	{"Tcu",  "Evaded Authentic"},
	{"cu",   "Evaded Authentic"},
	{"ctu",  "Evaded Authentic"},
	{"cux",  "Evaded Authentic"},
	{"Ctu",  "Evaded Authentic"},
	{"CTux", "Evaded Authentic"},
	{"Cu",   "Evaded Authentic"},
	{"PTbc", "Evaded Authentic"},
	{"BQTat", "Inverted Authentic"},
	{"CQ",   "Inverted Authentic"},
	{"CQT",  "Inverted Authentic"},
	{"CQTa", "Inverted Authentic"},
	{"CQTu", "Inverted Authentic"},
	{"CQTt", "Inverted Authentic"},
	{"CQt",  "Inverted Authentic"},
	{"CQtx", "Inverted Authentic"},
	{"CQx",  "Inverted Authentic"},
	{"CQxz", "Inverted Authentic"},
	{"CQz",  "Inverted Authentic"},
	{"BTa",  "Evaded Inverted Authentic"},
	{"Qc",   "Evaded Inverted Authentic"},
	{"Qcu",  "Evaded Inverted Authentic"},
	{"QTy",  "Abandoned Inverted Authentic"},
	{"Qy",   "Abandoned Inverted Authentic"},
	{"Qyz",  "Abandoned Inverted Authentic"},
	{"Qty",  "Abandoned Inverted Authentic"},
	{"C",    "Quince"},
	{"CL",   "Leaping Contratenor"},
	{"CLT",  "Leaping Contratenor"},
	{"CLTz", "Leaping Contratenor"},
	{"CP",   "Incomplete 9-8-5"},
	{"Pc",   "Evaded 9-8-5"},
	{"CPT",  "9-8-5"},
	{"CPTz", "9-8-5"},
	{"CPt",  "Evaded 9-8-5"},
	{"PTc",  "Evaded 9-8-5"},
	{"PTcx", "Evaded 9-8-5"},
	{"Pct",  "Evaded 9-8-5"},
	{"CT",   "Clausula Vera"},
	{"CTa",  "Clausula Vera"},
	{"CTaz", "Clausula Vera"},
	{"CTc",  "Clausula Vera"},
	{"CTtz", "Clausula Vera"},
	{"CTu",  "Clausula Vera"},
	{"CTt",  "Clausula Vera"},
	{"CTx",  "Clausula Vera"},
	{"CTz",  "Clausula Vera"},
	{"Ctxz", "Evaded Clausula Vera"},
	{"Ctz",  "Evaded Clausula Vera"},
	{"Cp",   "Evaded Clausula Vera"},
	{"Cpt",  "Evaded Clausula Vera"},
	{"Ct",   "Evaded Clausula Vera"},
	{"CTp",  "Evaded Clausula Vera"},  // TODO: check this, perhaps it shouldn't be evaded
	{"CTpt", "Evaded Clausula Vera"},  // TODO: check this, perhaps it shouldn't be evaded
	{"ctz",  "Evaded Clausula Vera"},
	{"bxy",  "Abandoned Authentic"},
	{"by",   "Abandoned Authentic"},
	{"byz",  "Abandoned Authentic"},
	{"cx",   "Abandoned Authentic"},
	{"CTxz", "Abandoned Authentic"},
	{"Ctx",  "Abandoned Authentic"},
	{"ctx",  "Abandoned Authentic"},
	{"Cuxz", "Abandoned Authentic"},
	{"Cx",   "Abandoned Authentic"},
	{"Cxz",  "Abandoned Authentic"},
	{"cxz",  "Abandoned Authentic"},
	{"BTcx", "Abandoned Authentic"},
	{"Bbtyz","Abandoned Authentic"},
	{"Bbyz", "Abandoned Authentic"},
	{"By",   "Abandoned Authentic"},
	{"Bxy",  "Abandoned Authentic"},
	{"Bxyz", "Abandoned Authentic"},
	{"Byz",  "Abandoned Authentic"},
	{"BTuy", "Abandoned Authentic"},
	{"BTy",  "Abandoned Authentic"},
	{"BTyz", "Abandoned Authentic"},
	{"Bty",  "Abandoned Authentic"},
	{"Btyz", "Abandoned Authentic"},
	{"Tcux", "Abandoned Authentic"},
	{"Tby",  "Abandoned Authentic"},
	{"Tbuy", "Abandoned Authentic"},
	{"Tuy",  "Abandoned Authentic"},
	{"uxy",  "Abandoned Authentic"},
	{"uyz",  "Abandoned Authentic"},
	{"uy",   "Abandoned Authentic"},
	{"Cz",   "Abandoned Clausula Vera"},
	{"Ty",   "Abandoned Clausula Vera"},
	{"Tty",  "Abandoned Clausula Vera"},
	{"cz",   "Abandoned Clausula Vera"},
	{"ty",   "Abandoned Clausula Vera"},
	{"yz",   "Abandoned Clausula Vera"},
	{"ct",   "Evaded Clausula Vera"},
	{"BTat", "Evaded Altizans Only"},
	{"BTaz", "Evaded Altizans Only"},
	{"Ta",   "Evaded Altizans Only"},
	{"Tat",  "Evaded Altizans Only"},
	{"Tax",  "Evaded Altizans Only"},
	{"Taz",  "Evaded Altizans Only"},
	{"Tc",   "Evaded Clausula Vera"},
	{"Tct",  "Evaded Clausula Vera"},
	{"Tcx",  "Evaded Clausula Vera"},
	{"Tcxz", "Evaded Clausula Vera"},
	{"Tcz",  "Evaded Clausula Vera"},
	{"Txy",  "Abandoned Authentic"},
	{"txy",  "Abandoned Authentic"},
	{"txyz", "Abandoned Authentic"},
	{"xy",   "Abandoned Authentic"},
	{"xyz",  "Abandoned Authentic"},
	// Empty-string labels suppress the cadence annotation entirely (no LO line,
	// no UNKNOWN).  Use these to filter false-positive CVF combinations.
	};

	for (const auto& entry : labels) {
		m_cadenceLabels.emplace(entry[0], entry[1]);
	}
}

//////////////////////////////
//
// Tool_autocadence::addCadenceDefinition --
//

void Tool_autocadence::addCadenceDefinition(const std::string& funcL, const std::string& funcU,
		const std::string& name, const std::string& regex) {
	m_definitions.resize(m_definitions.size() + 1);
	m_definitions.back().setDefinition(funcL, funcU, name, regex);
}




//////////////////////////////
//
// Tool_autocadence::prepareAbbreviations --
//

void Tool_autocadence::prepareAbbreviations(HumdrumFile& infile) {
	vector<HTp> kstarts;
	infile.getKernSpineStartList(kstarts);
	m_abbr.clear();
	m_abbr.resize(kstarts.size());
	for (int i=0; i<(int)kstarts.size(); i++) {
		HTp current = kstarts[i]->getNextToken();
		while (current && !current->isData()) {
			if (current->isInstrumentAbbreviation()) {
				m_abbr.at(i) = (*current).substr(3);
				break;
			}
			current = current->getNextToken();
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::prepareDissonanceNames -- Only labeling suspensions for now.
//

void Tool_autocadence::prepareDissonanceNames(void) {
	m_dissonanceNames.clear();

	m_dissonanceNames.emplace("s", "binary suspension");
	m_dissonanceNames.emplace("S", "ternary suspension");
	m_dissonanceNames.emplace("g", "binary suspension agent");
	m_dissonanceNames.emplace("G", "ternary suspension agent");
}



//////////////////////////////
//
// Tool_autocadence::prepareCvfNames -- Counterpoint voice function names and abbreviations.
//

void Tool_autocadence::prepareCvfNames(void) {
	m_functionNames.clear();

	// Realized Cadential Voice Functions (uppercase letters):
	m_functionNames.emplace("C", "Cantizans");
	m_functionNames.emplace("A", "Altizans");
	m_functionNames.emplace("T", "Tenorizans");
	m_functionNames.emplace("B", "Bassizans");
	m_functionNames.emplace("L", "Leaping Contratenor");
	m_functionNames.emplace("P", "Plagal Bassizans");
	m_functionNames.emplace("S", "Sestizans");
	m_functionNames.emplace("Q", "Quintizans");

	// Evaded Cadential Voice Functions (lowercase letters):
	m_functionNames.emplace("c", "Evaded Cantizans");
	m_functionNames.emplace("a", "Evaded Altizans");
	m_functionNames.emplace("t", "Evaded Tenorizans");
	m_functionNames.emplace("b", "Evaded Bassizans");
	m_functionNames.emplace("u", "Evaded Bassizans (down third");

	// Abandoned Cadential Voice Functions (also lowercase letters):
	m_functionNames.emplace("x", "Abandoned Bassizans");
	m_functionNames.emplace("y", "Abandoned Cantizans");
	m_functionNames.emplace("z", "Abandoned Tenorizans");

}



//////////////////////////////
//
// Tool_autocadence::prepareDissonances -- Run the dissonance analysis
//     from Tool_dissonant and store each label on its note as the
//     "auto" "dissonance" parameter.
//

void Tool_autocadence::prepareDissonances(HumdrumFile& infile) {
	Tool_dissonant dissonant;
	vector<vector<string>> labels;
	dissonant.getDissonanceLabels(infile, labels);

	vector<HTp> kernspines;
	infile.getKernSpineStartList(kernspines);
	if (labels.size() != kernspines.size()) {
		cerr << "VOICE COUNTS FOR DISSONANCE ANALYSIS DO NOT MATCH." << endl;
		return;
	}

	for (int v=0; v<(int)labels.size(); v++) {
		int track = kernspines[v]->getTrack();
		for (int i=0; i<infile.getLineCount(); i++) {
			if (!infile[i].isData()) {
				continue;
			}
			const string& label = labels[v][i];
			if (label.empty() || (label == ".")) {
				continue;
			}
			// Store the label on the last **kern token of the voice's track
			// on this line (the last subspine if the track is split).
			HTp target = NULL;
			for (int j=0; j<infile[i].getFieldCount(); j++) {
				HTp token = infile.token(i, j);
				if (token->isKern() && (token->getTrack() == track)) {
					target = token;
				}
			}
			if (target) {
				target->setValue("auto", "dissonance", label);
			}
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::fillInLastMeloficInterval --
//

void Tool_autocadence::fillInLastMelodicInterval(HumdrumFile& infile) { 

	vector<HTp> sstarts;
	infile.getKernSpineStartList(sstarts);

	// Fill in the notes for each part
	vector<vector<HTp>> notes(sstarts.size());
	for (int i=0; i<(int)notes.size(); i++) {
		notes[i].reserve(infile.getLineCount());
		getTokenList(sstarts[i], notes[i]);
	}

	// Calculate the diatonic interval for each note in each part:
	vector<vector<int>> diatonic(notes.size());
	vector<vector<string>> interval(notes.size());
	for (int i=0; i<(int)notes.size(); i++) {
		calculateVoiceIntervals(notes[i], diatonic[i], interval[i]);
	}

//	for (int i=0; i<(int)notes.size(); i++) {
//		for (int j=0; j<(int)notes[i].size(); j++) {
//			cout << "!!\t" << notes[i][j];
//			cout << "\t" << diatonic[i][j];
//			cout << "\t" << interval[i][j];
//			cout << endl;
//		}
//	}


	// Allocate and fill in m_lastmel
	m_lastmel.resize(infile.getLineCount());
	for (int i=0; i<infile.getLineCount(); i++) {
		m_lastmel[i].resize(infile[i].getFieldCount());
	}
	// store into m_lastmel:
	for (int i=0; i<(int)notes.size(); i++) {
		for (int j=0; j<(int)notes[i].size(); j++) {
			if (interval.at(i).at(j).empty()) {
				continue;
			}
			int row = notes.at(i).at(j)->getLineIndex();
			int col = notes.at(i).at(j)->getFieldIndex();
			HTp token = infile.token(row,col);
			//string iname = interval.at(i).at(j);
			string iname = getIntervalName(interval.at(i).at(j));
			token->setValue("auto", "lastmel", iname);

			m_lastmel.at(row).at(col) = interval.at(i).at(j);
		}
	}
	
}



//////////////////////////////
//
// Tool_autocadence::getIntervalName --
//

string Tool_autocadence::getIntervalName(const string& b40) {
	if (b40 == "0")   return "1";

	if (b40 == "5")   return "2";
	if (b40 == "6")   return "2";
	if (b40 == "-5")  return "-2";
	if (b40 == "-6")  return "-2";

	if (b40 == "11")  return "3";
	if (b40 == "-11") return "-3";
	if (b40 == "12")  return "3";
	if (b40 == "-12") return "-3";

	if (b40 == "17")  return "4";
	if (b40 == "-17")  return "-4";
	if (b40 == "23")  return "5";
	if (b40 == "-23") return "-5";

	if (b40 == "29") return "6";
	if (b40 == "28") return "6";
	if (b40 == "-29") return "-6";
	if (b40 == "-28") return "-6";

	if (b40 == "35") return "7";
	if (b40 == "34") return "7";
	if (b40 == "-35") return "-7";
	if (b40 == "-34") return "-7";

	if (b40 == "40") return "8";
	if (b40 == "-40") return "-8";

	// Compound equivalents (simple interval + octave(s) in base-40):
	if (b40 == "57")  return "11";   // P11 = P4 + P8
	if (b40 == "-57") return "-11";
	if (b40 == "63")  return "12";   // P12 = P5 + P8
	if (b40 == "-63") return "-12";
	if (b40 == "97")  return "18";   // P18 = P4 + 2×P8
	if (b40 == "-97") return "-18";
	if (b40 == "103") return "19";   // P19 = P5 + 2×P8
	if (b40 == "-103") return "-19";

	return b40;
}



//////////////////////////////
//
// Tool_autocadence::calculateVoiceIntervals --
//

void Tool_autocadence::calculateVoiceIntervals(const std::vector<HTp>& contents,
		std::vector<int>& diatonic, std::vector<string>& interval) {

	diatonic.resize(contents.size());
	for (int i=0; i<(int)contents.size(); i++) {
		if (contents[i]->find("r") == string::npos) {
			//int octave = Convert::kernToOctaveNumber(contents[i]);
			diatonic[i] = Convert::kernToBase40(contents[i]);
			// diatonic[i] += octave * 40;
		}
	}

	interval.resize(contents.size());
	for (int i=1; i<(int)contents.size(); i++) {
		if (diatonic[i] == 0) {
			interval.at(i) = "R";
		} else if (diatonic[i-1] == 0) {
			interval.at(i) = "R";
		} else {
			int inv = diatonic[i] - diatonic[i-1];
			//if (inv  < 0) {
			//	inv--;
			//} else {
			//	inv++;
			//}
			interval.at(i) =  to_string(inv);
		}
	}

	// duplicate intervals for secondarty tied notes
	for (int i=1; i<(int)contents.size(); i++) {
		if ((contents[i]->find('_') != string::npos) || 
			(contents[i]->find(']') != string::npos)) {
			if (interval[i] == "1") {
				interval[i] = interval[i-1];
			}
		}
	}
}



//////////////////////////////
//
// Tool_autocadence::getTokenList --
//

void Tool_autocadence::getTokenList(HTp start, std::vector<HTp>& holder) { 
	HTp current = start;
	while (current) {
		if (current->isKern() && current->isData() && !current->isNull()) {
			holder.push_back(current);
		}
		current = current->getNextToken();
	}
	return;
}

// END_MERGE

} // end namespace hum
