([1,2] | try del (.["a"]) catch .),
([1,2] | try delpaths ([["a"]]) catch .),
({"a":1} | try delpaths ([[0]]) catch .),
("abc" | try delpaths ([["a"]]) catch .),
([1,2] | try delpaths ([["a","b"]]) catch .),
([1,2,3] | del (.[-0.5])),
([1,2,3] | del (.[-1.5])),
([1,2,3] | del (.[1.5])),
([1,2,3] | delpaths ([[-0.5],[0]]))
