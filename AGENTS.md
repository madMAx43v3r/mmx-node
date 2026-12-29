# C++ conventions

Guard nullable pointers and optionals with a local `if` before dereferencing.
Never rely on a function's current implementation to rule out null.
Skip null checks immediately after `std::make_shared`, `std::make_unique`,
and generated VNX `::create()` wrappers. They throw on failure.

```cpp
if(auto result = evaluate(tx, context, true)) {
    return *result;
}
throw std::logic_error("missing simulation result");
```

Use a regular `bool` parameter for simple flags instead of a template parameter.
