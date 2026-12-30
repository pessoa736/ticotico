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

#include "suggestjob.h"

#if defined(TIC_SUGGEST_JOB)

#include "studio/threads.h"

// The texts of one index, copied: the editor's own change under the thread.
typedef struct
{
    const struct tic_script* script;
    SuggestSource* sources;
    s32 count;
    char* text; // the names and the texts, one after the other

} Texts;

struct SuggestJob
{
    Lock lock;
    Signal signal;
    Thread thread;
    bool started;

    // the rest is by `lock`
    bool quit;
    bool working;
    bool pending;
    Texts texts;

    bool ready;
    const struct tic_script* script;
    Suggest done;
};

static void freeTexts(Texts* texts)
{
    free(texts->sources);
    free(texts->text);
    *texts = (Texts){0};
}

static bool copyTexts(Texts* texts, const struct tic_script* script, const SuggestSource* sources, s32 count)
{
    size_t size = 1;

    for(s32 i = 0; i < count; i++)
        size += (size_t)sources[i].size + 1 + (sources[i].name ? strlen(sources[i].name) + 1 : 0);

    *texts = (Texts){.script = script, .count = count, .text = malloc(size), .sources = malloc(sizeof(SuggestSource) * (size_t)MAX(count, 1))};

    if(!texts->text || !texts->sources)
    {
        freeTexts(texts);
        return false;
    }

    char* at = texts->text;

    for(s32 i = 0; i < count; i++)
    {
        SuggestSource* source = &texts->sources[i];
        *source = sources[i];

        source->text = at;
        memcpy(at, sources[i].text, (size_t)source->size);
        at += source->size;
        *at++ = '\0';

        if(sources[i].name)
        {
            const size_t length = strlen(sources[i].name) + 1;
            source->name = at;
            memcpy(at, sources[i].name, length);
            at += length;
        }
    }

    return true;
}

static THREAD_RESULT work(void* data)
{
    SuggestJob* job = data;
    Suggest index;
    suggest_init(&index);

    lockTake(&job->lock);

    while(!job->quit)
    {
        if(!job->pending)
        {
            signalWait(&job->signal, &job->lock);
            continue;
        }

        Texts texts = job->texts;
        job->texts = (Texts){0};
        job->pending = false;
        job->working = true;
        lockGive(&job->lock);

        suggest_index(&index, texts.script, texts.sources, texts.count);

        lockTake(&job->lock);
        const Suggest done = job->done;
        job->done = index;
        job->script = texts.script;
        job->ready = true;
        job->working = false;
        index = done;
        freeTexts(&texts);
    }

    lockGive(&job->lock);
    suggest_free(&index);

    return THREAD_RETURN;
}

SuggestJob* suggest_job_new(void)
{
    SuggestJob* job = calloc(1, sizeof *job);

    if(job)
        lockInit(&job->lock, &job->signal);

    return job;
}

void suggest_job_free(SuggestJob* job)
{
    if(!job)
        return;

    if(job->started)
    {
        lockTake(&job->lock);
        job->quit = true;
        signalSend(&job->signal);
        lockGive(&job->lock);
        threadJoin(job->thread);
    }

    freeTexts(&job->texts);
    suggest_free(&job->done);
    lockFree(&job->lock, &job->signal);
    free(job);
}

bool suggest_job_start(SuggestJob* job, const struct tic_script* script, const SuggestSource* sources, s32 count)
{
    Texts texts;

    if(!job || !copyTexts(&texts, script, sources, count))
        return false;

    if(!job->started && !(job->started = threadStart(&job->thread, work, job)))
    {
        freeTexts(&texts);
        return false;
    }

    lockTake(&job->lock);
    freeTexts(&job->texts);
    job->texts = texts;
    job->pending = true;
    signalSend(&job->signal);
    lockGive(&job->lock);

    return true;
}

bool suggest_job_busy(SuggestJob* job)
{
    if(!job)
        return false;

    lockTake(&job->lock);
    const bool busy = job->pending || job->working || job->ready;
    lockGive(&job->lock);

    return busy;
}

bool suggest_job_ready(SuggestJob* job)
{
    if(!job)
        return false;

    lockTake(&job->lock);
    const bool ready = job->ready;
    lockGive(&job->lock);

    return ready;
}

bool suggest_job_take(SuggestJob* job, const struct tic_script* script, Suggest* suggest)
{
    if(!job)
        return false;

    lockTake(&job->lock);
    const bool taken = job->ready && job->script == script;
    job->ready = false;

    if(taken)
    {
        const Suggest last = *suggest;
        *suggest = job->done;
        job->done = last;
        suggest->size = 0;
    }

    lockGive(&job->lock);

    return taken;
}

#else

SuggestJob* suggest_job_new(void)
{
    return NULL;
}

void suggest_job_free(SuggestJob* job)
{
    (void)job;
}

bool suggest_job_start(SuggestJob* job, const struct tic_script* script, const SuggestSource* sources, s32 count)
{
    (void)job;
    (void)script;
    (void)sources;
    (void)count;
    return false;
}

bool suggest_job_busy(SuggestJob* job)
{
    (void)job;
    return false;
}

bool suggest_job_ready(SuggestJob* job)
{
    (void)job;
    return false;
}

bool suggest_job_take(SuggestJob* job, const struct tic_script* script, Suggest* suggest)
{
    (void)job;
    (void)script;
    (void)suggest;
    return false;
}

#endif
