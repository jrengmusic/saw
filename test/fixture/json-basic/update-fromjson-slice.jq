("[\"abcdefgh\"]" | fromjson | .[0] | .[2:5]) as $s | [range(1000) | tostring | fromjson] | [length, $s]
