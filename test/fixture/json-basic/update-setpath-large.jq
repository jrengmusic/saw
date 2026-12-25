reduce range(300) as $i ({}; .["k\(($i * 7919) % 300)"] = $i) | [length, .k7, (keys | length), ([.[]] | add), (to_entries[0:3])]
