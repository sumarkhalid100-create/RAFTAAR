#pragma once
#include <algorithm>
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>
// Our own data structures. std::vector is used only as a growable array.
namespace dsa {
// Higher(a,b) is true exactly when a should be nearer the root than b.
// Every parent dominates its children. No std::priority_queue is used.
template<class T, class Higher = std::less<T>> class BinaryHeap {
    std::vector<T> items;  // the tree is stored in one array
    Higher higher;  // rule that decides which item goes nearer the root
public:
    bool empty() const { return items.empty(); }
    std::size_t size() const { return items.size(); }
    const T& top() const {  // read the best item without removing it
        if (empty()) throw std::runtime_error("Heap is empty");
        return items[0];
    }
    void push(T value) {  // insert: O(log n)
        items.push_back(std::move(value));  // add at the end, so the tree stays complete
        std::size_t i = items.size() - 1;
        while (i && higher(items[i], items[(i-1)/2])) {  // sift up while the item beats its parent
            std::swap(items[i], items[(i-1)/2]); i = (i-1)/2;  // parent index = (i-1)/2
        }
    }
    T pop() {  // remove the root: O(log n)
        T result = top();
        items[0] = std::move(items.back()); items.pop_back();  // move the last item to the root
        std::size_t i = 0;
        while (2*i+1 < items.size()) {  // sift down while a left child exists
            std::size_t child = 2*i+1;  // left child index
            if (child+1 < items.size() && higher(items[child+1],items[child])) ++child;  // choose the better child
            if (!higher(items[child], items[i])) break;  // heap order is correct, so stop
            std::swap(items[i], items[child]); i = child;
        }
        return result;
    }
    const std::vector<T>& layout() const { return items; }  // array view for the DSA laboratory page
};

// Linear-probing hash table. No deletion: cancelled records remain trackable.
// Rehash before the load exceeds 0.65. Collisions wrap around the array.
template<class T> class IntHashTable {
    struct Slot { bool occupied=false; int key=0; T value{}; };  // one place in the table
    std::vector<Slot> slots = std::vector<Slot>(17);  // starting capacity
    std::size_t count=0;
    std::size_t hash(int key) const {  // gives the home slot of a key
        return (static_cast<std::size_t>(static_cast<unsigned>(key))*2654435761u) % slots.size();  // multiply, then take the remainder
    }
    void grow() {  // rehash into a bigger table
        auto old = std::move(slots);
        slots = std::vector<Slot>(old.size()*2+1); count=0;  // new capacity = 2 * old + 1
        for (auto& s : old) if (s.occupied) put(s.key,std::move(s.value));  // insert again, because slots depend on capacity
    }
public:
    std::size_t size() const { return count; }
    std::size_t capacity() const { return slots.size(); }
    T* find(int key) {  // search: O(1) on average
        std::size_t i=hash(key),start=i;  // begin at the home slot
        do { if (!slots[i].occupied) return nullptr;  // empty slot: key is not stored
             if (slots[i].key==key) return &slots[i].value;  // key found
             i=(i+1)%slots.size(); } while(i!=start);  // linear probing: next slot, wrapping to 0
        return nullptr;
    }
    const T* find(int key) const { return const_cast<IntHashTable*>(this)->find(key); }
    T& at(int key) { auto* p=find(key); if(!p)throw std::runtime_error("Tracking ID not found"); return *p; }  // like find, but throws if the ID is missing
    const T& at(int key) const { auto* p=find(key); if(!p)throw std::runtime_error("Tracking ID not found"); return *p; }
    void put(int key,T value) {  // insert or update
        if (auto* old=find(key)) { *old=std::move(value); return; }  // key exists: change only its value
        if ((count+1)*100 > slots.size()*65) grow();  // grow before the load passes 65%
        std::size_t i=hash(key); while(slots[i].occupied) i=(i+1)%slots.size();  // probe to the first empty slot
        slots[i]={true,key,std::move(value)}; ++count;
    }
    std::vector<const T*> values() const {  // all stored parcels
        std::vector<const T*> out; out.reserve(count);
        for(auto& s:slots) if(s.occupied) out.push_back(&s.value);
        return out;
    }
    std::size_t displaced() const {  // counts items that are not in their home slot
        std::size_t n=0; for(std::size_t i=0;i<slots.size();++i)
            if(slots[i].occupied && hash(slots[i].key)!=i) ++n;
        return n;
    }
};

// Growable circular FIFO queue: head/tail advance modulo capacity.
template<class T> class CircularQueue {
    std::vector<T> data=std::vector<T>(8);  // starting capacity 8
    std::size_t head=0,count=0;  // head = front position, count = number of items
public:
    bool empty() const { return count==0; }
    void push(T value) {  // insert at the rear
        if(count==data.size()) {  // full: double the array
            std::vector<T> bigger(data.size()*2);
            for(std::size_t i=0;i<count;++i) bigger[i]=std::move(data[(head+i)%data.size()]);  // copy in queue order, starting from head
            data=std::move(bigger); head=0;
        }
        data[(head+count)%data.size()]=std::move(value); ++count;  // the rear is head+count, wrapped with %
    }
    T pop() {  // remove from the front: O(1)
        if(empty())throw std::runtime_error("Queue is empty");
        T result=std::move(data[head]); head=(head+1)%data.size(); --count; return result;  // move head one step, wrapping to 0
    }
};
// Stack: last in, first out. Used for undo.
template<class T> class Stack {
    std::vector<T> data;
public:
    bool empty()const{return data.empty();}
    std::size_t size()const{return data.size();}
    void push(T x){data.push_back(std::move(x));}  // add on top
    T pop(){if(empty())throw std::runtime_error("Nothing to undo in this session"); T x=std::move(data.back());data.pop_back();return x;}  // remove from the top
};

// Stable O(n log n) merge sort, O(n) buffer. Used for the parcel manifest.
template<class T,class Less> void mergeSort(std::vector<T>& a,Less less) {
    if(a.size()<2)return;
    std::vector<T> temp(a.size());  // extra array for merging
    std::function<void(std::size_t,std::size_t)> sort=[&](std::size_t lo,std::size_t hi){
        if(hi-lo<2)return;  // one item is already sorted
        std::size_t mid=(lo+hi)/2;sort(lo,mid);sort(mid,hi);  // divide and sort both halves
        std::size_t i=lo,j=mid,k=lo;  // i = left half, j = right half, k = temp
        while(i<mid && j<hi)temp[k++]=less(a[j],a[i])?a[j++]:a[i++];  // on a tie take the left item, so the sort is stable
        while(i<mid)temp[k++]=a[i++];  // copy the rest of the left half
        while(j<hi)temp[k++]=a[j++];  // copy the rest of the right half
        for(k=lo;k<hi;++k)a[k]=temp[k];  // copy the merged part back
    };
    sort(0,a.size());  // sort the whole array
}
} // namespace dsa
