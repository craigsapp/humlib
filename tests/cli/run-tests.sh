#!/usr/bin/env bash
#
# Run the command-line regression tests.
#
# Each test case is a file tests/cli/<suite>/<case>.krn of the form:
#
#    !!!command: degx --sustain
#    <input data>
#    !!!expected:
#    <expected output>
#
# The humlib programs are taken from bin/, and the input data is passed
# on stdin.  The command can also be a pipeline.
#
# Usage:
#    tests/cli/run-tests.sh [--update] [<filter>...]
#
# A filter is the name of a suite or of a program used in a command.
# --update adds the expected output to the tests that have none yet.
# --programs only lists the programs the selected tests need.
#

set -u

testdir=$(cd "$(dirname "$0")" && pwd)
clidir=$testdir/../../cli

update=0
listPrograms=0
filters=""
for argument in "$@"; do
	case $argument in
		--update)   update=1 ;;
		--programs) listPrograms=1 ;;
		*)          filters+=" $argument" ;;
	esac
done

useColor=0
[ -t 1 ] && useColor=1
[ -n "${FORCE_COLOR:-}" ] && useColor=1
[ -n "${NO_COLOR:-}" ] && useColor=0

color() {
	if [ $useColor -eq 1 ]; then
		printf '\033[%sm%s\033[0m' "$1" "$2"
	else
		printf '%s' "$2"
	fi
}

green()   { color 32 "$1"; }
red()     { color 31 "$1"; }
gray()    { color 2 "$1"; }
boldRed() { color '1;31' "$1"; }

milliseconds() {
	perl -MTime::HiRes=time -e 'printf "%.0f\n", time * 1000'
}

indent() {
	sed "s/^/$1/"
}

colorDiff() {
	if [ $useColor -eq 1 ]; then
		sed -e $'s/^-.*/\033[31m&\033[0m/' -e $'s/^+.*/\033[32m&\033[0m/' -e $'s/^@@.*/\033[2m&\033[0m/'
	else
		cat
	fi
}

programsOf() {
	local word
	for word in $(sed -n '1s/^!!!command: *//p' "$1" | tr '|' '\n' | awk '{ print $1 }'); do
		[ -e "$clidir/$word.cpp" ] && printf '%s\n' "$word"
	done
}

firstMissingProgram() {
	local program
	for program in $(programsOf "$1"); do
		[ -x "$bindir/$program" ] || { printf '%s' "$program"; return; }
	done
}

isSelected() {
	local file=$1 filter
	[ -z "$filters" ] && return 0
	for filter in $filters; do
		[ "$filter" = "$(basename "$(dirname "$file")")" ] && return 0
		programsOf "$file" | grep -qx -- "$filter" && return 0
	done
	return 1
}

selectedTests() {
	local file
	for file in "$testdir"/*/*.krn; do
		[ -e "$file" ] && isSelected "$file" && printf '%s\n' "$file"
	done
}

runSuite() {
	local suitedir=$1 files=$2 file
	local suite=${suitedir#"$testdir"/}
	local total=0 failedCount=0 failures="" start
	start=$(milliseconds)

	printf ' '
	while IFS= read -r file; do
		local command input expected actual missing hasExpected=0 failure="" detail=""
		command=$(sed -n '1s/^!!!command: *//p' "$file")
		input=$(awk 'NR > 1 && /^!!!expected:/ { exit } NR > 1' "$file")
		expected=$(awk 'found; /^!!!expected:/ { found = 1 }' "$file")
		missing=$(firstMissingProgram "$file")
		grep -q '^!!!expected:' "$file" && hasExpected=1
		total=$((total + 1))

		if [ -z "$command" ]; then
			failure="the first line must be !!!command:"
		elif [ -n "$missing" ]; then
			failure="not built: bin/$missing"
		elif [ $hasExpected -eq 0 ] && [ $update -eq 0 ]; then
			failure="no !!!expected: (run with --update)"
		else
			actual=$(printf '%s\n' "$input" | PATH="$bindir:$PATH" bash -o pipefail -c "$command" 2>&1)
			if [ $hasExpected -eq 0 ]; then
				printf '!!!command: %s\n%s\n!!!expected:\n%s' "$command" "$input" "${actual:+$actual$'\n'}" > "$file"
			elif [ "$actual" != "$expected" ]; then
				failure=$command
				detail=$(diff -u --label expected --label actual \
						<(printf '%s\n' "$expected") <(printf '%s\n' "$actual") | colorDiff)
			fi
		fi

		if [ -z "$failure" ]; then
			green '.'
		else
			boldRed '×'
			failedCount=$((failedCount + 1))
			failures+="   $(red '×') $(basename "$file")"$'\n'
			failures+="     $(gray '→') $failure"$'\n'
			[ -n "$detail" ] && failures+="$(indent '       ' <<< "$detail")"$'\n'
		fi
	done <<< "$files"
	printf '\n'

	local tests="$total tests" duration
	[ $total -eq 1 ] && tests="1 test"
	duration="$(($(milliseconds) - start))ms"

	if [ $failedCount -eq 0 ]; then
		printf ' %s %s %s\n\n' "$(green '✓')" "$suite" "$(gray "($tests) $duration")"
	else
		printf ' %s %s %s\n' "$(red '❯')" "$suite" "$(gray "($tests | $failedCount failed) $duration")"
		printf '%s\n' "$failures"
	fi
	[ $failedCount -eq 0 ]
}

tests=$(selectedTests)
if [ -z "$tests" ]; then
	echo "no tests match:$filters" >&2
	exit 1
fi

if [ $listPrograms -eq 1 ]; then
	while IFS= read -r file; do programsOf "$file"; done <<< "$tests" | sort -u
	exit
fi

bindir=$(cd "${BINDIR:-$testdir/../../bin}" && pwd)

status=0
while IFS= read -r suitedir; do
	runSuite "$suitedir" "$(grep -F "$suitedir/" <<< "$tests")" || status=1
done < <(sed 's|/[^/]*$||' <<< "$tests" | sort -u)
exit $status
