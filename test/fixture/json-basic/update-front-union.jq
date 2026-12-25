reduce range(40) as $i ({}; {("k\($i % 7)"): $i} + .) | del(.k3) | .k5 = "x" | . + {"k0": 1, "z": 2} | [., keys, length]
