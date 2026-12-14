#pragma once

struct Scores {
    int tp = 0, fp = 0, fn = 0, tn = 0;

    void add(bool expected, bool kept) {
        if (expected) kept ? ++tp : ++fn;
        else kept ? ++fp : ++tn;
    }

    double precision() const { return double(tp) / (tp + fp); }
    double recall() const { return double(tp) / (tp + fn); }
    double f1() const { return 2.0 * tp / (2 * tp + fp + fn); }
};
