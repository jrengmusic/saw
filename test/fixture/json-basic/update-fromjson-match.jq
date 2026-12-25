("\"" + ("a," * 50) + "\"" | fromjson) | [match("a"; "g") | .offset as $offset | ([range(200)] | tojson | fromjson | length) + $offset]
