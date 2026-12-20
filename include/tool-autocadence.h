//
// Programmer:    Craig Stuart Sapp <craig@ccrma.stanford.edu>
// Creation Date: Sun Feb 16 13:21:38 PST 2025
// Last Modified: Sun Mar  2 11:57:48 PST 2025
// Filename:      tool-autocadence.h
// URL:           https://github.com/craigsapp/humlib/blob/master/include/tool-autocadence.h
// Syntax:        C++11; humlib
// vim:           ts=3 nowrap noexpandtab
//
// Description:   Automatic detection of cadences in Renaissance music.
//

#ifndef _TOOL_AUTOCADENCE_H
#define _TOOL_AUTOCADENCE_H

#include "HumTool.h"
#include "HumdrumFile.h"

// #include <algorithm>
#include <map>
#include <ostream>
#include <regex>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace hum {

// START_MERGE

class Tool_autocadence : public HumTool {
	class CadenceDefinition {
		public:
			std::string m_funcL;
			std::string m_funcU;
			std::string m_name;
			std::string m_regex;
			std::regex  m_compiled;
			void setDefinition(const std::string& funcL, const std::string& funcU,
					const std::string& name, const std::string& regex) {
				m_funcL = funcL;
				m_funcU = funcU;
				m_name = name;
				m_regex = regex;
				m_compiled.assign(regex);
				// int count = std::count(text.begin(), text.end(), target);
			}
	};

	public:
		            Tool_autocadence           (void);
		           ~Tool_autocadence           () {};

		bool        run                 (HumdrumFileSet& infiles);
		bool        run                 (HumdrumFile& infile);
		bool        run                 (const std::string& indata, std::ostream& out);
		bool        run                 (HumdrumFile& infile, std::ostream& out);
		void        initialize          (void);
		void        finally             (void);

	protected:
		void        processFile         (HumdrumFile& infile);
		void        fillInLastMelodicInterval(HumdrumFile& infile);
		void        getTokenList        (HTp start, std::vector<HTp>& holder);
		void        calculateVoiceIntervals(const std::vector<HTp>& contents,
		                                    std::vector<int>& diatonic,
		                                    std::vector<std::string>& interval);
		void        generateCounterpointStrings(std::vector<HTp>& kspines, int indexL, int indexU);
		std::string generateCounterpointString(std::vector<std::vector<HTp>>& pairings, int index);
      void        printModules        (std::vector<std::string>& modules, int lowerPart, int upperPart);
		void        fillNotes           (std::vector<HTp>& voice, HTp exinterp);
		std::string getDiatonicIntervalString  (int lower, int upper);
		int         getDiatonicInterval        (int lower, int upper);
		void        prepareCadenceDefinitions  (void);
		void        prepareCadenceLabels       (void);
		void        addCadenceLabel            (std::string definition, std::string label);
		void        addCadenceDefinition       (const std::string& funcL, const std::string& funcU,
		                                        const std::string& name, const std::string& regex);
		void        prepareLowestPitches       (HumdrumFile& infile);
		void        preparePitchInfo           (HumdrumFile& infile);
		void        prepareDiatonicPitches     (HumdrumFile& infile);
		void        printExtractedPitchInfo    (HumdrumFile& infile);
		void        printExtractedIntervalInfo (HumdrumFile& infile);
		void        prepareIntervalInfo        (HumdrumFile& infile);
		int         getPairIndex               (HTp lowerExInterp, HTp upperExInterp);
		void        prepareTrackToVoiceIndex   (HumdrumFile& infile, std::vector<HTp> kspines);
		void        printIntervalManipulatorLine(HumdrumFile& infile, int index, int kcount);
		void        printIntervalDataLine      (HumdrumFile& infile, int index, int kcount);
		void        printIntervalDataLineScore (HumdrumFile& infile, int index, int kcount);
		void        printIntervalLine          (HumdrumFile& infile, int index, int kcount, const std::string& tok);
		void        prepareAbbreviations       (HumdrumFile& infile);
		void        prepareIntervalSequences   (HumdrumFile& infile);
		void        prepareSinglePairSequences (HumdrumFile& infile, int vindex, int pindex);
		std::string generateSequenceString     (HumdrumFile& infile, int lindex, int vindex, int pindex);
		void        printSequenceInfo          (void);
		void        printSequenceMatches       (void);
		void        printSequenceMatches2      (void);
		void        searchIntervalSequences    (void);
		void        printScore                 (HumdrumFile& infile);
		void        printMatchCount            (void);
		void        printCadenceTable          (void);
		void        markupScore                (HumdrumFile& infile);
		void        addMatchToScore            (HumdrumFile& infile, int matchIndex);
		int         getRegexSliceCount         (const std::string& regex);
		void        colorNotes                 (HTp startTok, HTp endTok);
		void        prepareDefinitionList      (std::set<int>& list);
		void        printRegexTable            (void);
		void        printDefinitionRow         (int index);
		void        prepareCvfNames            (void);
		void        prepareDissonanceNames     (void);
		std::string getFunctionNames           (const std::string& input);
		std::string getDissonanceNames         (const std::string& input);
		void        highlightNoteAttack        (HTp startTok);
		bool        getCadenceEndSliceNotes    (HTp& endL, HTp& endU, int count, HumdrumFile& infile,
		                                        int lindex, int vindex, int pindex);
		void        prepareDissonances         (HumdrumFile& infile);
		void        identifySuspensionsAndAgents(HumdrumFile& infile);
		std::string sortUniqueChars            (const std::string& input);
		void        fillInMajorMinor           (HumdrumFile& infile);
		void        prepareTriad               (HumdrumFile& infile, int line);
		const std::string& getTriadRoot        (HumdrumFile& infile, int line);
		const std::string& getTriadQuality     (HumdrumFile& infile, int line);
		void        prepareMeasureNumbers      (HumdrumFile& infile);
		bool        getPhrygian                (HumdrumFile& infile, int index);
		int         getSignedSemitoneHarmonic  (HTp lower, HTp upper);
		std::string getIntervalName            (const std::string& b40);
		std::string getTriadData               (HumdrumFile& infile, int line);
		std::string getCadenceLabel            (const std::string& cvflabel);
		std::string getCadenceDisplayText      (const std::string& label);
		void        prepareCadenzeSempliciAnalyses (HumdrumFile& infile);
		void        prepareClosingCounts       (HumdrumFile& infile);
		void        prepareExtremisBass        (HumdrumFile& infile);
		void        prepareAverageNoteDuration (HumdrumFile& infile);
		void        prepareMensurationChanges  (HumdrumFile& infile);
		void        preparePlineAttacks        (HumdrumFile& infile);
		void        prepareMetricPositions     (HumdrumFile& infile);
		void        preparePlagalCadences      (HumdrumFile& infile);
		bool        hasPlagalBassLeap          (int eventIndex);
		bool        hasPlagalSectionEnd        (HumdrumFile& infile, int eventIndex,
		                                        int firstLine);
		void        markPlagalSlices           (HumdrumFile& infile, int eventIndex,
		                                        int firstLine);
		bool        isSliceTriad               (HumdrumFile& infile, int line);
		bool        isSectionBreakLine         (HumdrumFile& infile, int line);
		int         findSliceWindowStart       (HumdrumFile& infile, int firstLine);
		bool        buildTriadSlices           (HumdrumFile& infile, int startLine,
		                                        HumNum stopTime);
		void        assignSliceBass            (void);
		int         getPlagalArrivalLine       (HumdrumFile& infile, int k,
		                                        bool lastSliceQ);
		bool        isPlagalArrival            (int index);
		void        prepareTerminalLong        (HumdrumFile& infile);
		bool        hasTerminalLongBass        (HumdrumFile& infile, int line,
		                                        unsigned long long voices, int pc);
		bool        hasBassSectionEnd          (HumdrumFile& infile, int line,
		                                        unsigned long long voices, int pc);
		int         getPitchClassMask          (HumdrumFile& infile, int index);
		bool        hasSectionBreak            (HumdrumFile& infile, int endLine);
		bool        isDoubleBarline            (HumdrumFile& infile, int index);
		bool        hasSectionBreakBetween     (HumdrumFile& infile, int startLine,
		                                        int endLine);
		bool        meetsCadenzeSempliciCriteria (HumdrumFile& infile, int index);
		double      getCadenzeSempliciStrength (HumdrumFile& infile, int index,
		                                        const std::string& cvflabel);
		std::string getCadenzeSempliciStrengthText (double strength);
		std::string getCadenzeSempliciCategory (double strength);
		std::string writeCadenzeSempliciLine (std::ostream& out, const std::string& label,
		                                        double strength);
		bool        hasFifthAsHighestNote      (HumdrumFile& infile, int index);
		bool        hasLongArrivalNotes        (HumdrumFile& infile, int index);
		bool        hasRealVoiceBassizans      (HumdrumFile& infile, int index);
		bool        hasMensurationChange       (HumdrumFile& infile, int index);
		bool        hasPlineAfterArrival       (HumdrumFile& infile, int index);
		bool        hasDoubleBarEnding         (HumdrumFile& infile, int index);
		int         getMetricPositionPoints    (int index);
		bool        hasIncorrectBassizans      (int index);
		bool        hasClosingVoicesAtArrival  (int index);
		bool        hasNoEnsuingSuspension     (HumdrumFile& infile, int index);
		bool        hasPreviousMajorSonority   (HumdrumFile& infile, int index);
		bool        hasLeadingToneToRoot       (HumdrumFile& infile, int index);
		int         arrivalRootPitchClass      (HumdrumFile& infile, int index);
		bool        isUppercaseRootObservation (const std::string& root);
		int         rootObservationToPitchClass(const std::string& root);
		bool        isSuspensionLabel          (const std::string& label);
		bool        isCadentialSuspensionPair  (HTp lower, HTp upper);

	private:

		// m_definitions: A list of the cadence regular expression definitions.
		std::vector<Tool_autocadence::CadenceDefinition> m_definitions;

		// m_pitches: A list of the diatonic pitches for the score, organized
		// in a 2-D array that matches the line/field number of the notes.
		// Middle C is 28, rests are 0, and negative values are sustained
		// pitches.
		std::vector<std::vector<int>> m_pitches;

		// m_lowestPitch: the lowest sounding pitch at every instance in the score.
		// the pitch is stored as an absolute diatonic pitch, middle C is 28, 0 is a rest
		std::vector<int> m_lowestPitch;

		// m_lowestPitchIndex: the lowest sounding pitch field index.
		std::vector<int> m_lowestPitchIndex;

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
		std::vector<std::vector<std::vector<std::tuple<std::string, HTp, HTp>>>> m_intervals;

		// m_sequences: The counterpoint interval strings which are searched
		// with the regular expressions in m_definitions.
		// Dimensions:
		//    0: voice index
		//    1: voice pair index
		//    2: an array of tuples, only one which is used.  zero length means no sequence.
		// Parameters for tuple:
		//    0: sequence to search
		//    1: first note of sequence in score (lower voice)
		//    2: first note of sequence in score (upper voice)
		//    3: vector of ints listing matches where int is the m_definitions index(es) that match.
		std::vector<std::vector<std::vector<std::tuple<std::string, HTp, HTp, std::vector<int>>>>> m_sequences;

		// m_matches: List of sequences that match to a cadence formula.  The list contains
		// the vindex, pindex, and nth sequence in m_sequences.
		std::vector<std::vector<int>> m_matches;

		// m_trackToVoiceIndex: Mapping from track to voice index (starting with 0)
		// for the lowest voice).
		std::vector<int> m_trackToVoiceIndex;

		// m_abbr: voice abbreviations to prefix interval data in score for voices.
		// Indexed by voice (lowest = 0).
		std::vector<std::string> m_abbr;

		// m_functionNames: mapping from CVF abbreviation to full name of CFV.
		std::map<std::string, std::string> m_functionNames;

		// m_dissonanceNames: mapping from dissonance abbreviation to full name of dissonance.
		std::map<std::string, std::string> m_dissonanceNames;

		// m_cadenceLabels: mapping from part function to full name of cadence.
		std::map<std::string, std::string> m_cadenceLabels;

		// m_barnum: mapping from line to measure number (of fist spine);
		std::vector<int> m_barnum;

		// m_lastmel: The last melodic interval (diatonic)
		std::vector<std::vector<std::string>> m_lastmel;

		// m_closingCounts: closing-voice count at each line, matching Tool_closing.
		// Data lines are 0 or more; non-data lines are -1.
		std::vector<int> m_closingCounts;

		// m_extremisLastmel: last melodic interval of the extremis lowest
		// line at each original-file line (diatonic interval name as int,
		// e.g. 4 or -5).  0 means no interval / rest.
		std::vector<int> m_extremisLastmel;

		// m_extremisPrevB40: base-40 pitch of the previous extremis lowest-line
		// event, stored on the line where the following event starts.
		// 0 means no previous note (start of piece or after a rest).
		std::vector<int> m_extremisPrevB40;

		// m_extremisB40: base-40 pitch of the extremis lowest-line event that
		// starts on each line (0 when no event starts there, or a rest).
		std::vector<int> m_extremisB40;

		// m_averageNoteDuration: mean tied duration (in quarter notes) of all
		// note attacks in the piece, used by the Cadenze Semplici soft criteria.
		double m_averageNoteDuration = 0.0;

		// m_mensurationChanges: true on interpretation lines where a **kern
		// spine changes its *M, *met or *omet value.
		std::vector<bool> m_mensurationChanges;

		// m_plineAttacks: for each data line, true by track (index 0 unused)
		// when that voice starts a poetic line (*pline) on that line.
		// Empty for non-data lines.
		std::vector<std::vector<bool>> m_plineAttacks;

		// m_metricPositions: metpos value of each line (1 for the start of
		// a measure, larger for weaker positions, 0 for none).
		std::vector<int> m_metricPositions;

		bool m_hasSuspensionMarkersQ = false;

		// options:
		bool m_intervalsQ               = false; // -i: show counterpoint interval infomation
		bool m_intervalsOnlyQ           = false; // -I: show counterpoint interval infomation but
		                                         //     do not do cadence analysis
		bool m_printRawDiatonicPitchesQ = false; // -p: display m_pitches after filling
		int  m_sequenceLength           = 9;     // maximum regex interval sequence length
		bool m_matchesQ                 = false; // -m: display sequences that match to cadence formula(s)
		bool m_printSequenceInfoQ       = false; // -s: print list of interval sequences
		bool m_countQ                   = false; // --count: print number of cadences found
		bool m_colorQ                   = false; // -c: color matched cadence formula
		std::string m_triadColor        = "salmon"; // -C: color triad analysis
		std::string m_color             = "dodgerblue"; // --color "string" to set matched notes to a specific color
		bool m_showFormulaIndexQ        = false; // -f: show formulation index after CVF label
		bool m_evenNoteSpacingQ         = false; // -e: compress notation (verovio option evenNoteSpacing)
		bool m_regexQ                   = false; // -r: show table of matched regular expressions
		bool m_popupQ                   = true;  // --pop: show popup when hoving over CFV lables (to be implemented)
		bool m_nobackQ                  = false; // -B: don't highlight start of sustain at start of cadence definition
		bool m_showSuspensionsQ         = true;  // !-S: show suspension/agent labels in output score
		bool m_lowestQ                  = false; // -l: use lowest note to define suspensions instead of dissonance analysis
		bool m_repeatQ                  = false; // -r: allow repeated notes
		bool m_infoQ                    = false; // -i print info only
		bool m_tableQ                   = false; // -t: print cadence-type count table
		int  m_authenticLabels          = 1;     // -a: Authentic cadence label mode (0-4, default 1; 0 = skip semplici and plagal analyses)
		bool m_fileQ                    = false; // -f print filename info
		bool m_lastQ                    = false;  // -L
		bool m_markupQ                  = false; // -M
		bool m_rootQ                    = false; // --root
		bool m_qualityQ                 = false; // -q
		bool m_triadQ                   = false; // -q|--root

		int         m_cadenceCount = 0;
		std::map<std::string, int> m_cadenceTypeCounts;
		bool        m_deferTableQ = false; // -t: print table once in finally()
		std::string m_marker = "@";
		std::string m_suspensionMarker = "N";
		std::string m_suspensionColor  = "crimson";
		std::stringstream m_info;
		std::string m_lastMelColor     = "limegreen";
		// Triad analysis for each line (getTriadicQuality()).  Lines are
		// analyzed when first needed, so read them with getTriadRoot() and
		// getTriadQuality(), never directly.
		std::vector<std::string> m_quality;
		std::vector<std::string> m_root;
		std::vector<bool> m_triadDone;
		std::map<std::string, bool> m_triadOptions;

		// m_bassEvents: notes of the synthetic lowest line from extremis
		// (rests left out), used for Plagal detection.
		struct BassEvent {
			int    line = -1; // line where the note is attacked
			HumNum start;  // start time in quarter notes from start of piece
			HumNum end;    // end time in quarter notes from start of piece
			int    pc = 0; // pitch class (C=0)
			unsigned long long voices = 0; // tracks of the real voices sounding it (bit = track)
		};
		std::vector<BassEvent> m_bassEvents;

		// m_plagalArrival: true on the line where a Plagal cadence arrives.
		std::vector<bool> m_plagalArrival;

		// TriadSlice: a run of sonorities with the same triad, used for
		// Plagal detection (see preparePlagalCadences()).
		struct TriadSlice {
			int    startLine = -1;
			int    endLine   = -1;    // line that ends the slice (line count at end of piece)
			std::string root;         // --root token, such as "F" (major) or "g" (minor)
			int    rootPc    = -1;
			std::string quality;      // "M", "m", "d" (diminished) or "A" (augmented)
			bool   majorQ    = true;
			bool   sectionEndQ = false; // ended by a double barline or section label
			HumNum start;
			HumNum end;
			std::vector<HumNum> bassDur = std::vector<HumNum>(12, 0); // bass time per pitch class
			// Real voices (track bits) that sound each bass pitch class.
			std::vector<unsigned long long> bassVoices = std::vector<unsigned long long>(12, 0);
			int    startBassPc = -1;      // bass note sounding where the slice starts
			unsigned long long startBassVoices = 0;
			int    startBassLine = -1;    // where that bass note was attacked
			HumNum startBassTime;
			int    mainBassPc = -1;
		};
		// m_slices: the triad slices around the current Plagal candidate.
		std::vector<TriadSlice> m_slices;

		// m_terminalLong: **kern signifier for terminal longs (from RDF).
		std::string m_terminalLong;
		bool m_foundEmpytTriad = false;
		bool m_hasTriadColor = false;
		bool m_removeWeakQ = false;
};

// END_MERGE

} // end namespace hum

#endif /* _TOOL_AUTOCADENCE_H */



