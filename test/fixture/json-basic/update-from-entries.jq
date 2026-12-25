[range(40) | {key: ("k" + (. % 15 | tostring)), value: .}] | from_entries
