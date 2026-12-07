#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include "rolling_mad.hpp"
#include <cmath>
#include <cstring>
#include <new>
#include <variant>

namespace {

template<class T>
class OrderedWindow {
    std::vector<T> ring_;
    int width_;
    size_t next_ = 0;
    std::unique_ptr<rolling_mad::OrderedSamples<T>> ordered_;
public:
    explicit OrderedWindow(int width) : width_(width) {}
    bool push(T x, typename rolling_mad::Distance<T>::type &result) {
        if (!ordered_) {
            ring_.push_back(x);
            if (ring_.size() < static_cast<size_t>(width_)) return false;
            try { ordered_ = std::make_unique<rolling_mad::OrderedSamples<T>>(ring_); }
            catch (...) { ring_.pop_back(); throw; }
        } else {
            const T old = ring_[next_];
            if (old != x) ordered_->replace(old, x);
            ring_[next_] = x;
            if (++next_ == ring_.size()) next_ = 0;
        }
        result = ordered_->value();
        return true;
    }
};
using State = std::variant<rolling_mad::Window, OrderedWindow<std::int64_t>, OrderedWindow<double>>;
constexpr char capsule_name[] = "rolling_mad.Window";

void free_state(PyObject* capsule) {
    delete static_cast<State*>(PyCapsule_GetPointer(capsule, capsule_name));
}
PyObject* cpp_error() {
    try { throw; }
    catch (const std::bad_alloc&) { return PyErr_NoMemory(); }
    catch (const std::exception& e) { PyErr_SetString(PyExc_RuntimeError, e.what()); }
    return nullptr;
}
PyObject* new_state(PyObject*, PyObject* args) {
    int w;
    const char* dtype;
    if (!PyArg_ParseTuple(args, "is", &w, &dtype)) return nullptr;
    if (w <= 0 || w % 2 == 0) {
        PyErr_SetString(PyExc_ValueError, "window size must be positive and odd");
        return nullptr;
    }
    try {
        std::unique_ptr<State> s;
        if (std::strcmp(dtype, "int16") == 0)
            s = std::make_unique<State>(std::in_place_index<0>, w);
        else if (std::strcmp(dtype, "int64") == 0)
            s = std::make_unique<State>(std::in_place_index<1>, w);
        else if (std::strcmp(dtype, "float64") == 0)
            s = std::make_unique<State>(std::in_place_index<2>, w);
        else { PyErr_SetString(PyExc_ValueError, "unknown numeric type"); return nullptr; }
        PyObject* capsule = PyCapsule_New(s.get(), capsule_name, free_state);
        if (capsule) s.release();
        return capsule;
    } catch (...) { return cpp_error(); }
}

PyObject* accept(State& s, PyObject* item) {
    if (PyBool_Check(item)) {
        PyErr_SetString(PyExc_TypeError, "expected a numeric measurement, received a boolean");
        return nullptr;
    }
    if (s.index() == 2) {
        double x = PyFloat_AsDouble(item);
        if (PyErr_Occurred()) return nullptr;
        if (!std::isfinite(x)) {
            PyErr_SetString(PyExc_ValueError, "float64 measurements must be finite");
            return nullptr;
        }
        double radius;
        if (std::get<2>(s).push(x, radius)) return PyFloat_FromDouble(radius);
    } else {
        // CPython 3.9 also accepts __int__ here, which can truncate floats.
        if (!PyIndex_Check(item)) {
            PyErr_SetString(PyExc_TypeError, "integer measurements must support __index__");
            return nullptr;
        }
        long long x = PyLong_AsLongLong(item);
        if (x == -1 && PyErr_Occurred()) return nullptr;
        if (s.index() == 0) {
            if (x < -32768 || x > 32767) {
                PyErr_SetString(PyExc_OverflowError, "measurement is outside signed int16");
                return nullptr;
            }
            rolling_mad::Radius radius;
            if (std::get<0>(s).push(static_cast<rolling_mad::Sample>(x), radius))
                return PyLong_FromUnsignedLong(radius);
        } else {
            std::uint64_t radius;
            if (std::get<1>(s).push(static_cast<std::int64_t>(x), radius))
                return PyLong_FromUnsignedLongLong(radius);
        }
    }
    Py_RETURN_NONE;
}
PyObject* push(PyObject*, PyObject* args) {
    PyObject *capsule, *item;
    if (!PyArg_ParseTuple(args,"OO",&capsule,&item)) return nullptr;
    auto* s = static_cast<State*>(PyCapsule_GetPointer(capsule,capsule_name));
    if (!s) return nullptr;
    try { return accept(*s,item); } catch (...) { return cpp_error(); }
}
using Ref = std::unique_ptr<PyObject, decltype(&Py_DecRef)>;
PyObject* extend(PyObject*, PyObject* args) {
    PyObject *capsule, *values;
    if (!PyArg_ParseTuple(args, "OO", &capsule, &values)) return nullptr;
    auto* s = static_cast<State*>(PyCapsule_GetPointer(capsule,capsule_name));
    if (!s) return nullptr;
    Ref it(PyObject_GetIter(values), Py_DecRef);
    if (!it) return nullptr;
    Ref out(PyList_New(0), Py_DecRef);
    if (!out) return nullptr;
    try {
        while (PyObject* raw = PyIter_Next(it.get())) {
            Ref item(raw, Py_DecRef);
            Ref result(accept(*s,item.get()), Py_DecRef);
            if (!result) return nullptr;
            if (result.get() != Py_None && PyList_Append(out.get(),result.get()) < 0) return nullptr;
        }
    } catch (...) { return cpp_error(); }
    return PyErr_Occurred() ? nullptr : out.release();
}
PyMethodDef methods[] = {
    {"new",new_state,METH_VARARGS,nullptr}, {"push",push,METH_VARARGS,nullptr},
    {"extend",extend,METH_VARARGS,nullptr}, {nullptr,nullptr,0,nullptr}
};
PyModuleDef module = {PyModuleDef_HEAD_INIT, "_rolling_mad", nullptr, -1, methods,
                      nullptr, nullptr, nullptr, nullptr};
}
PyMODINIT_FUNC PyInit__rolling_mad() { return PyModule_Create(&module); }
