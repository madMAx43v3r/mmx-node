# C++ conventions

Guard every pointer and optional dereference (`*` or `->`) with a local `if`.
Never dereference a function call directly or rely on its current implementation
or return type to guarantee safety. Prefer a scoped check.

```cpp
if(auto result = evaluate(tx, context, true)) {
    return *result;
}
throw std::logic_error("missing simulation result");
```

Use a regular `bool` parameter for simple flags instead of a template parameter.
