([null,[1]] | [recurse]),
([null,[1]] | [recurse (.[]?)]),
([[[1]]] | [flatten (0.5), flatten (1), flatten (2)]),
("a" | try normals catch .),
({"a":[1,2]} | transpose),
([[1],[2,3]] | transpose),
(["a", null, [], true, {}, 1, 0, infinite, nan] | map ([isnormal, isinfinite, isnan]))
