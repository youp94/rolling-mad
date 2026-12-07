import sys

from setuptools import Extension, setup

compile_args = ["/std:c++17", "/O2"] if sys.platform == "win32" else ["-std=c++17", "-O3"]

extension = Extension(
    "_rolling_mad",
    sources=["src/native/bindings.cpp"],
    include_dirs=["."],
    depends=["rolling_mad.hpp", "src/native/ordered_window.hpp"],
    language="c++",
    extra_compile_args=compile_args,
)

setup(ext_modules=[extension])
