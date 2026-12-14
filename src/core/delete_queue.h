#ifndef FM_DELETE_QUEUE_H
#define FM_DELETE_QUEUE_H
namespace fm {
// remove() owns recursive traversal; the queue itself is iterative, so selecting
// thousands of paths does not consume thousands of stack frames. Failed and
// unattempted paths stay queued. Never mutate the UI selection from the worker.
template<class Queue,class Remove,class Cancel,class Missing>
int DrainDeleteQueue(Queue &pending,Queue &completed,Remove remove,Cancel cancel,Missing missing) {
    while(!pending.empty()) {
        if(cancel())return 0;
        const int result=remove(pending.back());
        // removePath may observe cancellation after unlinking the top path.
        if(result<0)return result;
        if(result==0 && !missing(pending.back()))return 0;
        completed.push_back(pending.back());
        pending.pop_back();
        if(result==0)return 0;
    }
    return 1;
}
}
#endif
