#pragma once
#include "engine.hpp"
#include <iostream>
#include <random>
#include <set>
namespace raftaar {
inline void tests() {  // automatic tests, run with --test
    int checks=0;
    auto check=[&](bool condition,const string& label){++checks;if(!condition)throw std::runtime_error("TEST FAILED: "+label);};  // counts a check and stops if it fails
    auto rejects=[&](auto action,const string& label){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}check(rejected,label);};  // checks that a wrong action is rejected
    dsa::BinaryHeap<int> heap;std::multiset<int> oracle;std::mt19937 rng(42);  // multiset is used only to check our heap
    for(int i=0;i<4000;++i){int n=int(rng()%10000);heap.push(n);oracle.insert(n);}
    while(!oracle.empty()){check(heap.pop()==*oracle.begin(),"handwritten heap versus multiset");oracle.erase(oracle.begin());}
    rejects([&]{heap.pop();},"empty heap rejects pop");
    dsa::IntHashTable<int> table;  // hash table: growth, search and update
    for(int i=0;i<3000;++i)table.put(i*17,i);
    for(int i=0;i<3000;++i)check(table.at(i*17)==i,"hash rehash preserves collisions");
    check(table.size()==3000&&table.find(-9)==nullptr,"hash size / miss");table.put(17,99);check(table.at(17)==99&&table.size()==3000,"hash update");
    dsa::CircularQueue<int> fifo;for(int i=0;i<100;++i)fifo.push(i);  // queue: order, growth and wrap-around
    for(int i=0;i<60;++i)check(fifo.pop()==i,"FIFO growth");
    for(int i=100;i<180;++i)fifo.push(i);
    for(int i=60;i<180;++i)check(fifo.pop()==i,"FIFO wraparound");
    vector<std::pair<int,int>> stable={{2,0},{1,1},{2,2},{1,3}};  // merge sort: equal items keep their order
    dsa::mergeSort(stable,[](auto a,auto b){return a.first<b.first;});check(stable[0].second==1&&stable[1].second==3&&stable[2].second==0,"stable merge sort");
    dsa::Stack<int> stack;stack.push(1);stack.push(2);check(stack.pop()==2&&stack.pop()==1,"LIFO undo stack");  // stack: last in, first out
    Graph g;g.edges[3].traffic=3;g.edges[23].closed=true;  // graph with one slow road and one closed road
    for(int a=0;a<int(g.zones.size());++a)for(int b=0;b<int(g.zones.size());++b)for(bool time:{false,true}){
        auto d=g.search(a,b,"dijkstra",time),f=g.search(a,b,"bellman",time);check(std::abs(d.cost-f.cost)<1e-7,"all-pairs Dijkstra/Bellman-Ford agreement");  // Dijkstra and Bellman-Ford must agree on every pair
        if(!d.path.empty()){check(d.path.front()==a&&d.path.back()==b,"route endpoints");check(g.search(a,b,"bfs",time).path.size()<=d.path.size(),"BFS minimizes hop count");}
    }
    for(auto&e:g.edges)e.closed=true;  // close all roads
    check(g.search(0,1).path.empty(),"disconnected graph");check(g.search(0,0).cost==0,"identity path");
    Engine e;int normal=e.book("Normal","",0,5,1,1),urgent=e.book("Urgent","03001234567",0,5,3,1),urgent2=e.book("Urgent 2","",0,5,3,1);  // full courier flow: booking, priority and dispatch
    check(e.dispatchOne()==urgent&&e.parcels.at(urgent).rider==2,"priority and nearest eligible rider");check(e.dispatchOne()==urgent2,"FIFO priority ties");
    double locked=e.parcels.at(urgent).fare;e.road(0,true,3);check(e.parcels.at(urgent).fare==locked,"locked quotation");
    for(int i=0;i<20;++i)e.advance();
    check(e.parcels.at(urgent).status=="Delivered","hop simulation reaches destination");
    check(e.riders[2].zone==5&&e.riders[2].parcel==-1,"rider arrives and is released");check(e.effective(e.parcels.at(normal))==3,"aging promotion");
    e.cancel(normal);check(e.parcels.at(normal).status=="Cancelled","cancellation");rejects([&]{e.cancel(urgent);},"delivered cancellation rejected");
    Engine capacity;for(auto&r:capacity.riders)r.capacity=5;int heavy=capacity.book("Heavy","",0,1,3,20);check(capacity.dispatchOne()==-1,"capacity enforcement");
    capacity.riders[0].capacity=25;capacity.riders[0].online=false;check(capacity.dispatchOne()==-1,"offline exclusion");capacity.riders[0].online=true;check(capacity.dispatchOne()==heavy,"heavy assignment");
    rejects([&]{capacity.availability(0,false);},"busy rider cannot go offline");
    Engine blocked;int id=blocked.book("Blocked","",0,1,3,1);blocked.dispatchOne();for(auto&x:blocked.graph.edges)x.closed=true;blocked.advance();check(blocked.parcels.at(id).status=="In transit"&&blocked.riders[2].zone==0,"blocked rider does not teleport");
    string snapshot=e.snapshot();Engine restored=Engine::restore(snapshot);check(restored.snapshot()==snapshot,"exact snapshot round trip");
    rejects([&]{Engine::restore(snapshot.substr(0,100));},"truncated save rejected");rejects([&]{Engine::restore("garbage");},"invalid header rejected");
    rejects([&]{e.book("Bad","",0,1,1,-1);},"invalid weight");rejects([&]{e.book("Bad","123",0,1,1,1);},"invalid phone");rejects([&]{e.book("Bad","",0,0,1,1);},"same-zone booking");
    rejects([&]{e.multiStop(0,{1,1},false);},"duplicate multistop");check(e.multiStop(0,{1,4,8},false).find("\"order\"")!=string::npos,"greedy multistop");
    std::cout<<"PASS: "<<checks<<" deterministic checks. Custom structures, all-pairs weighted routing, FIFO, capacity, aging, simulation, save validation.\n";
}
}
