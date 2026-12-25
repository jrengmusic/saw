reduce range(200) as $i (reduce range(200) as $j ({}; .["k\($j)"] = $j); if $i % 2 == 0 then del(.["k\($i)"]) else . end) | [length, keys_unsorted[0:4], .k3, .k4]
