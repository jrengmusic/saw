("x" | try format (null) catch .),
("x" | try format (1 + 1) catch .),
("x" | try format ("foo") catch .),
("x" | format ("json"))
