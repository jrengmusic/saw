([1,"a",null,true,2.5] | join (",")),
(["a","b"] | join (null)),
([[1]] | try join (",") catch .),
([] | join (","))
