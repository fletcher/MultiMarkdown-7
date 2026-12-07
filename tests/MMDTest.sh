#!/bin/bash

command="${1}"
args="${2}"
dir=${3}
ext_in="${4}"
ext_out="${5}"

passed=0
failed=0

for file in "$dir"/*.$ext_in; do
	# Look for matching file with desired extension
	target="${file%.*}.$ext_out"

	if [[ -f "$target" ]]; then
		name=$(basename -s .$ext "$target")

		answer=$(<"$target")

		# Require a successful conversion and matching output
		if output=$("$command" $args "$file") && [[ "$output" == "$answer" ]]; then
			echo "$name => OK"
			((passed++))
		else
			echo "$name => failed"
			((failed++))
			echo "$output" | diff "$target" -
		fi
	fi
done

echo "$passed passed; $failed failed."

exit $(( failed != 0 ))
