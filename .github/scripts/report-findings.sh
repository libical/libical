#!/usr/bin/env bash
#
# SPDX-FileCopyrightText: 2026 Contributors to the libical project <git@github.com:libical/libical>
# SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0
#
# Report compiler-style findings ("file:line:col: severity: message") from a
# static analysis tool as GitHub annotations and in the job summary.
# Never fails, so findings don't fail the run.
# usage: report-findings.sh <tool name> <output file>

tool="$1"
output="$2"
prefix="${GITHUB_WORKSPACE:-$PWD}/"

if [ ! -f "$output" ]; then
  echo "## $tool: no output; check the step that ran it" >>"${GITHUB_STEP_SUMMARY:-/dev/stdout}"
  exit 0
fi

findings=$(grep -E '^[^ :]+:[0-9]+:[0-9]+: (warning|error|style|performance|portability|information): ' "$output" |
  sed "s|^${prefix}||" | sort -u)
count=$(printf '%s' "$findings" | grep -c '^')

echo "$tool: $count findings"
printf '%s\n' "$findings"

# GitHub shows only the first few annotations of each type per step; the summary has them all
printf '%s\n' "$findings" | sed -nE 's/^([^:]+):([0-9]+):([0-9]+): [a-z]+: (.*)$/::warning file=\1,line=\2,col=\3::\4/p'

{
  echo "## $tool: $count findings"
  if [ "$count" -gt 0 ]; then
    echo '```'
    printf '%s\n' "$findings"
    echo '```'
  fi
} >>"${GITHUB_STEP_SUMMARY:-/dev/stdout}"
exit 0
