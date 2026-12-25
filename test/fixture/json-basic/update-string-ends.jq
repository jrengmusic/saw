[(reduce range(30) as $i (""; . + ($i | tostring))), (reduce range(30) as $i (""; ($i | tostring) + .)), (reduce range(30) as $i ("|"; if $i % 2 == 0 then . + "r" else "l" + . end))]
