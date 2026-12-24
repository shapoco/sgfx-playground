#!/bin/bash
# bench.sh PORT T COMMANDS...: the times at second T of the show (stopped there), then again after
# each of the commands ("ice 0"; "seek 30"; several joined by ";")
P=$1; T=$2; shift 2; a=("seek $T" +.4 "hold 1" +.5 stats +1.1 stats); n=4
for f in "$@"; do IFS=';' read -ra q <<< "$f"; a+=("${q[@]}" +.3 stats +1.8 stats); n=$((n+4)); done
python3 "$(dirname "$0")/board.py" "$P" $n "${a[@]}" 2>&1 | grep -E "^> [a-z]+ [0-9]|show: t|us:|panic|Guru" | awk '/^>/{l=l $0;next} /show:/{s=$0;next} /us:/{k++; if(k%2==0){print l; l=""; print "  " substr(s,1,165); print $0}} /panic|Guru/{print}'
