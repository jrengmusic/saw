(reduce range(20) as $i ({}; .["k\($i)"] = $i)) as $o | [($o | .k3 = "l"), ($o | .k3 = "r" | del(.k4)), $o]
