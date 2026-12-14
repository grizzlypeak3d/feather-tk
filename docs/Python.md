# Python

The Python bindings are on PyPI, as one wheel per platform for CPython 3.12
and later:
```sh
pip install feather-tk
```
```python
import feather_tk as ftk
```

The wheel also carries the C++ libraries, headers, and CMake package the
module is built on, so a project with its own bindings can build against the
same installation:
```sh
cmake -DCMAKE_PREFIX_PATH=$(python -c "import feather_tk; print(feather_tk.get_cmake_dir())") ...
```

To build a wheel from source, with the dependencies built along the way:
```sh
pip wheel ./feather-tk
```
