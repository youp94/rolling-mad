#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include "ordered_window.hpp"
#include <cmath>
#include <cstring>
#include <new>
#include <variant>

namespace {

using Int16Window = rolling_mad::Window;
using Int64Window = rolling_mad::OrderedWindow<std::int64_t>;
using FloatWindow = rolling_mad::OrderedWindow<double>;
using State = std::variant<Int16Window, Int64Window, FloatWindow>;
using PyRef = std::unique_ptr<PyObject, decltype(&Py_DecRef)>;

constexpr char capsule_name[] = "rolling_mad.Window";

void free_state(PyObject* capsule) {
    delete static_cast<State*>(PyCapsule_GetPointer(capsule, capsule_name));
}

PyObject* cpp_error() {
    try {
        throw;
    } catch (const std::bad_alloc&) {
        return PyErr_NoMemory();
    } catch (const std::exception& error) {
        PyErr_SetString(PyExc_RuntimeError, error.what());
    }
    return nullptr;
}

PyObject* new_state(PyObject*, PyObject* args) {
    int width;
    const char* dtype;
    if (!PyArg_ParseTuple(args, "is", &width, &dtype)) return nullptr;
    if (width <= 0 || width % 2 == 0) {
        PyErr_SetString(PyExc_ValueError, "window size must be positive and odd");
        return nullptr;
    }
    try {
        std::unique_ptr<State> state;
        if (std::strcmp(dtype, "int16") == 0)
            state = std::make_unique<State>(std::in_place_type<Int16Window>, width);
        else if (std::strcmp(dtype, "int64") == 0)
            state = std::make_unique<State>(std::in_place_type<Int64Window>, width);
        else if (std::strcmp(dtype, "float64") == 0)
            state = std::make_unique<State>(std::in_place_type<FloatWindow>, width);
        else {
            PyErr_SetString(PyExc_ValueError, "unknown numeric type");
            return nullptr;
        }
        PyObject* capsule = PyCapsule_New(state.get(), capsule_name, free_state);
        if (capsule) state.release();
        return capsule;
    } catch (...) {
        return cpp_error();
    }
}

PyObject* push_sample(State& state, PyObject* item) {
    if (PyBool_Check(item)) {
        PyErr_SetString(PyExc_TypeError, "expected a numeric measurement, received a boolean");
        return nullptr;
    }
    if (std::holds_alternative<FloatWindow>(state)) {
        double x = PyFloat_AsDouble(item);
        if (PyErr_Occurred()) return nullptr;
        if (!std::isfinite(x)) {
            PyErr_SetString(PyExc_ValueError, "float64 measurements must be finite");
            return nullptr;
        }
        double radius;
        if (std::get<FloatWindow>(state).push(x, radius)) return PyFloat_FromDouble(radius);
    } else {
        // CPython 3.9 also accepts __int__ here, which can truncate floats.
        if (!PyIndex_Check(item)) {
            PyErr_SetString(PyExc_TypeError, "integer measurements must support __index__; use dtype='float64' for non-integer values");
            return nullptr;
        }
        long long x = PyLong_AsLongLong(item);
        if (x == -1 && PyErr_Occurred()) return nullptr;
        if (std::holds_alternative<Int16Window>(state)) {
            if (x < -32768 || x > 32767) {
                PyErr_SetString(PyExc_OverflowError, "measurement is outside signed int16");
                return nullptr;
            }
            rolling_mad::Radius radius;
            if (std::get<Int16Window>(state).push(static_cast<rolling_mad::Sample>(x), radius))
                return PyLong_FromUnsignedLong(radius);
        } else {
            std::uint64_t radius;
            if (std::get<Int64Window>(state).push(static_cast<std::int64_t>(x), radius))
                return PyLong_FromUnsignedLongLong(radius);
        }
    }
    Py_RETURN_NONE;
}

PyObject* push(PyObject*, PyObject* args) {
    PyObject *capsule, *item;
    if (!PyArg_ParseTuple(args, "OO", &capsule, &item)) return nullptr;
    auto* state = static_cast<State*>(PyCapsule_GetPointer(capsule, capsule_name));
    if (!state) return nullptr;
    try {
        return push_sample(*state, item);
    } catch (...) {
        return cpp_error();
    }
}

PyObject* extend(PyObject*, PyObject* args) {
    PyObject *capsule, *values;
    if (!PyArg_ParseTuple(args, "OO", &capsule, &values)) return nullptr;
    auto* state = static_cast<State*>(PyCapsule_GetPointer(capsule, capsule_name));
    if (!state) return nullptr;
    PyRef it(PyObject_GetIter(values), Py_DecRef);
    if (!it) return nullptr;
    PyRef out(PyList_New(0), Py_DecRef);
    if (!out) return nullptr;
    try {
        while (PyObject* raw = PyIter_Next(it.get())) {
            PyRef item(raw, Py_DecRef);
            PyRef result(push_sample(*state, item.get()), Py_DecRef);
            if (!result) return nullptr;
            if (result.get() != Py_None && PyList_Append(out.get(), result.get()) < 0) return nullptr;
        }
    } catch (...) {
        return cpp_error();
    }
    return PyErr_Occurred() ? nullptr : out.release();
}

PyMethodDef methods[] = {
    {"new", new_state, METH_VARARGS, nullptr},
    {"push", push, METH_VARARGS, nullptr},
    {"extend", extend, METH_VARARGS, nullptr},
    {nullptr, nullptr, 0, nullptr},
};

PyModuleDef module = {
    PyModuleDef_HEAD_INIT, "_rolling_mad", nullptr, -1, methods,
    nullptr, nullptr, nullptr, nullptr
};
} // namespace

PyMODINIT_FUNC PyInit__rolling_mad() {
    return PyModule_Create(&module);
}
