import sys
from setuptools import Extension, setup

flags = ["/std:c++17", "/O2"] if sys.platform == "win32" else ["-std=c++17", "-O3"]
setup(ext_modules=[Extension("_rolling_mad", sources=["_rolling_mad.cpp"],
                             depends=["rolling_mad.hpp"], language="c++",
                             extra_compile_args=flags)])
