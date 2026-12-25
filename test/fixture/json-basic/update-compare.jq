({a:1,b:2} | .c = 3) as $v | [($v == {c:3,b:2,a:1}), ($v < {a:1,b:2}), ([$v,{a:0}] | sort), ($v | has("c"), contains({b:2})), ([$v] | index({a:1,b:2,c:3}))]
