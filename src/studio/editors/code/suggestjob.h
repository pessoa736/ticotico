// MIT License

// Copyright (c) 2017 Vadim Grigoruk @nesbox // grigoruk@gmail.com

// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:

// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.

// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#pragma once

#include "suggest.h"

// The index of the suggestion box made on a thread, for a cart whose text takes
// longer to read than a frame has to spare. The editor hands over a copy of the
// text and goes on with the index it has; the new one takes its place when it
// is ready. A build with no threads has none of this, and reads it on the spot.

enum
{
    // A text up to this size is read on the spot: a third of a millisecond.
    SUGGEST_DIRECT = 12 * 1024,
};

typedef struct SuggestJob SuggestJob;

// NULL where there are no threads. The thread starts with the first text.
SuggestJob* suggest_job_new(void);

// Waits for the text being read, a few milliseconds at the most.
void suggest_job_free(SuggestJob* job);

// Copies the sources and has their index made. Texts still waiting are
// replaced by these. False when it could not: they are the caller's to read.
bool suggest_job_start(SuggestJob* job, const struct tic_script* script, const SuggestSource* sources, s32 count);

// Whether an index is being made, or is there to be taken.
bool suggest_job_busy(SuggestJob* job);
bool suggest_job_ready(SuggestJob* job);

// The index that is ready into `suggest`, in the place of its own; the list of
// the last query goes with it. False when there is none, or when it is another
// language's.
bool suggest_job_take(SuggestJob* job, const struct tic_script* script, Suggest* suggest);
