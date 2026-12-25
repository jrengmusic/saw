([1,2] | try setpath ([{"start":"a","end":1}]; [3]) catch .),
([1,2] | try delpaths ([[{"start":"a","end":1}]]) catch .),
([1,2] | try .[{"start":1}] catch .),
([1,2] | try .["a":] catch .),
("abc" | try .["a":] catch .),
([1,2] | try setpath (["a"]; 1) catch .),
(null | .[{"start":"a"}])
