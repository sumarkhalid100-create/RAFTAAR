#pragma once
#include "dsa.hpp"
#include <chrono>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>

namespace raftaar {
using std::string; using std::vector;

// ==========================================
// JSON Escape, Time & Guard
// ==========================================
inline string json(const string& s) {  // makes text safe to put inside JSON
    std::ostringstream o; o << '"';
    for(unsigned char c:s) {
        if(c=='"'||c=='\\')o<<'\\'<<c;
        else if(c<32)o<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<int(c)<<std::dec;
        else o<<c;
    }
    o<<'"'; return o.str();
}
inline string timestamp() {  // current date and time for the history
    std::time_t t=std::time(nullptr); std::tm copy=*std::gmtime(&t);
    std::ostringstream o;o<<std::put_time(&copy,"%Y-%m-%d %H:%M:%S UTC");return o.str();
}
inline void require(bool condition,const string& message){if(!condition)throw std::runtime_error(message);}  // stops with an error message if a check fails

// ==========================================
// Map Structs & Graph Search
// ==========================================
struct Zone {string name;int x,y;};  // a vertex of the graph
struct Edge {int a,b;double km;bool closed=false;double traffic=1;};  // a two-way road: zones a and b
struct Trace {int node;double cost;};  // one visited zone, for the replay
struct Route {  // result of a route search
    double cost=1e15,km=0,minutes=0;vector<int> path;vector<Trace> trace;
    int expansions=0,relaxations=0;double micros=0;
};
class Graph {  // weighted, undirected graph of Karachi
public:
    vector<Zone> zones={  // 24 zones: name and map position
        {"Clifton",310,470},{"DHA",460,510},{"Saddar",360,360},
        {"PECHS",490,315},{"Gulshan-e-Iqbal",600,200},{"Gulistan-e-Johar",750,220},
        {"North Nazimabad",340,150},{"Liaquatabad",425,240},{"Malir",870,370},
        {"Korangi",660,440},{"SITE",230,260},{"Orangi",170,140},
        {"Shahrah-e-Faisal",620,335},{"Airport",860,285},{"Bahadurabad",505,245},
        {"FB Area",465,130},{"New Karachi",410,60},{"Surjani",230,45},
        {"Gulshan-e-Maymar",600,55},{"Scheme 33",765,115},{"Landhi",860,485},
        {"Shah Faisal Colony",750,375},{"Garden",290,330},{"Keamari",180,430}};
    vector<Edge> edges={  // 46 roads: zone, zone, km
        {0,1,7},{0,2,6},{1,9,12},{2,3,5},{2,7,7},{2,10,8},{3,4,8},
        {3,9,10},{4,5,6},{4,7,5},{5,8,14},{6,7,5},{6,11,8},
        {7,10,7},{8,9,12},{10,11,6},{3,5,12},{1,3,11},
        {3,12,5},{12,13,12},{12,21,7},{13,8,7},{13,5,9},{3,14,3},
        {14,4,4},{14,7,4},{6,15,6},{15,4,7},{15,16,6},{16,17,10},
        {17,11,12},{16,18,14},{18,19,10},{19,5,7},{19,4,10},
        {8,20,9},{9,20,13},{21,8,6},{21,9,8},{2,22,3},{22,10,5},
        {22,23,8},{23,0,8},{23,10,10},{6,16,9},{15,18,12}};
    void valid(int id)const{require(id>=0&&id<int(zones.size()),"Unknown Karachi zone");}
    double weight(const Edge& e,bool time)const{return time?e.km*2.4*e.traffic:e.km;}  // cost of a road: minutes or km
    vector<vector<std::pair<int,int>>> adjacency()const {  // builds the adjacency list
        vector<vector<std::pair<int,int>>> a(zones.size());
        for(int i=0;i<int(edges.size());++i)if(!edges[i].closed){  // closed roads are skipped
            a[edges[i].a].push_back({edges[i].b,i});a[edges[i].b].push_back({edges[i].a,i});  // add the road to both zones
        }return a;
    }
    int edgeBetween(int a,int b)const{  // finds the road between two neighbouring zones
        for(int i=0;i<int(edges.size());++i)if((edges[i].a==a&&edges[i].b==b)||(edges[i].a==b&&edges[i].b==a))return i;
        throw std::runtime_error("Route contains an invalid edge");
    }
    Route search(int source,int target,const string& algorithm="dijkstra",bool time=false)const {  // one function for all three algorithms
        valid(source);valid(target);
        require(algorithm=="dijkstra"||algorithm=="bfs"||algorithm=="bellman","Unknown routing algorithm");
        auto start=std::chrono::steady_clock::now();auto adj=adjacency();
        vector<double>d(zones.size(),1e15);vector<int>prev(zones.size(),-1);Route r;d[source]=0;  // d = best cost so far (1e15 = infinity), prev = previous zone
        if(algorithm=="dijkstra") {  // Dijkstra: always take the nearest zone
            using Node=std::pair<double,int>;dsa::BinaryHeap<Node> heap;heap.push({0,source});  // min-heap of (cost, zone)
            while(!heap.empty()) {
                auto [cost,u]=heap.pop();if(cost!=d[u])continue;  // skip an old entry that was improved later
                ++r.expansions;r.trace.push_back({u,cost});if(u==target)break;  // target reached: its cost is final
                for(auto [v,e]:adj[u]){double candidate=cost+weight(edges[e],time);  // cost of reaching v through u
                    if(candidate+1e-9<d[v]){d[v]=candidate;prev[v]=u;heap.push({candidate,v});++r.relaxations;}}  // relaxation: keep the smaller cost
            }
        }else if(algorithm=="bfs") {  // BFS: fewest roads, ignores km
            dsa::CircularQueue<int> queue;queue.push(source);  // our own FIFO queue
            while(!queue.empty()) {
                int u=queue.pop();++r.expansions;r.trace.push_back({u,d[u]});if(u==target)break;  // take the oldest zone in the queue
                for(auto [v,e]:adj[u]){(void)e;if(d[v]==1e15){d[v]=d[u]+1;prev[v]=u;queue.push(v);++r.relaxations;}}  // visit each zone only once
            }
        }else {  // Bellman-Ford: relax all roads again and again
            for(std::size_t pass=1;pass<zones.size();++pass) {  // at most V-1 passes
                bool changed=false;
                for(int u=0;u<int(zones.size());++u)if(d[u]<1e15){++r.expansions;
                    for(auto [v,e]:adj[u]){double candidate=d[u]+weight(edges[e],time);
                        if(candidate+1e-9<d[v]){d[v]=candidate;prev[v]=u;++r.relaxations;changed=true;}}}  // relaxation
                if(!changed)break;  // nothing improved, so stop early
            }
            for(int u=0;u<int(zones.size());++u)if(d[u]<1e15)r.trace.push_back({u,d[u]});
        }
        if(d[target]<1e15){
            for(int u=target;u!=-1;u=prev[u])r.path.push_back(u);  // follow prev back from the target
            std::reverse(r.path.begin(),r.path.end());  // put the path in source-to-target order
            for(std::size_t i=1;i<r.path.size();++i){auto&e=edges[edgeBetween(r.path[i-1],r.path[i])];r.km+=e.km;r.minutes+=e.km*2.4*e.traffic;}  // add up the km and minutes
            r.cost=algorithm=="bfs"?double(r.path.size()-1):(time?r.minutes:r.km);
        }
        r.micros=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();return r;
    }
    string routeJson(const Route&r)const{  // converts a route to JSON for the browser
        std::ostringstream o;o<<std::fixed<<std::setprecision(3);
        o<<"{\"reachable\":"<<(r.path.empty()?"false":"true")<<",\"km\":"<<r.km<<",\"minutes\":"<<r.minutes
         <<",\"cost\":"<<(r.path.empty()?0:r.cost)<<",\"expansions\":"<<r.expansions<<",\"relaxations\":"<<r.relaxations<<",\"micros\":"<<r.micros<<",\"path\":[";
        for(std::size_t i=0;i<r.path.size();++i){if(i)o<<',';o<<r.path[i];}o<<"],\"trace\":[";
        for(std::size_t i=0;i<r.trace.size();++i){if(i)o<<',';o<<"{\"node\":"<<r.trace[i].node<<",\"cost\":"<<r.trace[i].cost<<'}';}return o.str()+"]}";
    }
    string compare(int from,int to,bool time)const {  // runs all three algorithms on the same trip
        std::ostringstream o;o<<"{\"runs\":200,\"results\":[";bool first=true;
        for(string name:{"dijkstra","bfs","bellman"}) {
            Route r=search(from,to,name,time);double elapsed=0;  // first run gives the route and counters
            for(int i=0;i<200;++i)elapsed+=search(from,to,name,time).micros;  // 200 runs give a stable average time
            r.micros=elapsed/200;if(!first)o<<',';first=false;
            o<<"{\"algorithm\":"<<json(name)<<",\"route\":"<<routeJson(r)<<'}';
        }return o.str()+"]}";
    }
};

// ==========================================
// Models & Priority Comparator
// ==========================================
struct Event {string time,text;};  // one line of history
struct Parcel {  // all details of one booking
    int id=0,from=0,to=0,priority=1,rider=-1,bookedStep=0;
    double weight=1,fare=0;string customer,phone,status="Queued";vector<Event> history;
};
struct Rider {  // parcel = -1 means the rider is free
    string name;int zone=0,parcel=-1;double capacity=10,km=0;int deliveries=0;bool online=true;
};
// Priority job & comparator
struct Job {int priority,id;};  // heap item used for dispatch
struct UrgentFirst {bool operator()(const Job&a,const Job&b)const{return a.priority==b.priority?a.id<b.id:a.priority>b.priority;}};  // higher priority first, then the older ID

class Engine {
public:
    Graph graph;
    // Hash storage for parcels
    dsa::IntHashTable<Parcel> parcels;
    vector<Rider> riders={{"Hamza Ali",2,-1,10},{"Ayesha Khan",4,-1,5},{"Bilal Ahmed",0,-1,25},{"Danish Raza",8,-1,15},{"Fatima Noor",15,-1,8},{"Usman Tariq",20,-1,25}};  // name, zone, parcel, capacity in kg
    vector<Event> audit;int nextId=1001,step=0;bool aging=true;  // nextId never goes back, so IDs stay unique
    // Activity log of the system and history of each parcel
    void log(const string&s){audit.push_back({timestamp(),s});if(audit.size()>250)audit.erase(audit.begin());}  // keeps the latest 250 entries
    void event(Parcel&p,const string&s){p.history.push_back({timestamp(),s});}

    // Aging priority, booking, seeding, dispatch & cancel
    int effective(const Parcel&p)const{return aging?std::min(3,p.priority+(step-p.bookedStep)/6):p.priority;}  // waiting parcels gain 1 level every 6 steps, up to 3
    // The heap is built again each time, because aging changes priorities
    // Queued parcels priority heap
    dsa::BinaryHeap<Job,UrgentFirst> queue()const{
        dsa::BinaryHeap<Job,UrgentFirst> q;for(auto*p:parcels.values())if(p->status=="Queued")q.push({effective(*p),p->id});return q;
    }
    // All input is checked before anything is saved
    // Booking validation, fare lock & dispatch
    int book(string name,string phone,int from,int to,int priority,double weight) {
        require(!name.empty()&&name.size()<=60&&name.find_first_not_of(' ')!=string::npos&&std::all_of(name.begin(),name.end(),[](unsigned char c){return c>=32&&c!=127;}),"Customer must contain 1-60 printable characters");
        require(phone.empty()||(phone.size()==11&&phone.substr(0,2)=="03"&&phone.find_first_not_of("0123456789")==string::npos),"Phone must be an 11-digit Pakistani mobile number starting 03, or blank");
        require(priority>=1&&priority<=3&&std::isfinite(weight)&&weight>=0.1&&weight<=25,"Priority must be 1-3 and weight 0.1-25 kg");
        graph.valid(from);graph.valid(to);require(from!=to,"Pickup and destination must differ");  // pickup and destination must be different zones
        auto route=graph.search(from,to);require(!route.path.empty(),"No open route between these zones");  // shortest distance is used for the fare
        Parcel p;p.id=nextId++;p.from=from;p.to=to;p.priority=priority;p.weight=weight;p.customer=name;p.phone=phone;p.bookedStep=step;
        p.fare=std::round(120+route.km*18+weight*35+(priority==3?150:priority==2?70:0));  // base + distance + weight + service charge
        event(p,"Booking accepted. Fare locked at PKR "+std::to_string(int(p.fare)));parcels.put(p.id,p);log("Booked KHI-"+std::to_string(p.id));return p.id;
    }
    void seed(){if(parcels.size())return;  // 10 sample parcels for the demo
        book("Areeba / design samples","",0,5,3,1.5);book("SZABIST / project kit","",2,1,2,3);
        book("Saad / electronics","",4,8,1,2);book("Hira / documents","",6,3,3,0.5);
        book("Noor / book order","",10,9,2,4);book("Zain / medical supplies","",13,16,3,2);
        book("Mariam / art prints","",19,0,2,3.5);book("Ahmed / spare parts","",20,23,1,18);
        book("Sara / stationery","",15,14,2,6);book("Dawood / documents","",17,12,1,0.5);
    }
    int dispatchOne() {  // assigns one parcel to the best rider
        auto q=queue();  // max-heap of queued parcels
        while(!q.empty()) {
            auto job=q.pop();auto&p=parcels.at(job.id);int best=-1;double cost=1e15;  // most urgent parcel first
            if(graph.search(p.from,p.to,"dijkstra",true).path.empty())continue;  // destination unreachable: try the next parcel
            for(int i=0;i<int(riders.size());++i){auto&r=riders[i];if(!r.online||r.parcel!=-1||r.capacity<p.weight)continue;  // skip riders who are offline, busy or over capacity
                auto route=graph.search(r.zone,p.from,"dijkstra",true);if(!route.path.empty()&&route.cost+1e-9<cost){best=i;cost=route.cost;}}  // keep the rider with the smallest travel time (greedy)
            if(best<0)continue;  // no suitable rider: try the next parcel
            auto&r=riders[best];r.parcel=p.id;p.rider=best;p.status=r.zone==p.from?"In transit":"Picking up";  // assign the rider; already at pickup means In transit
            event(p,"Assigned to "+r.name+"; pickup ETA "+std::to_string(int(std::ceil(cost)))+" simulated minutes");
            log("Dispatched KHI-"+std::to_string(p.id)+" to "+r.name);return p.id;
        }return -1;  // -1 = nothing could be assigned
    }
    string dispatch(bool batch){int count=0,id=-1;do{id=dispatchOne();if(id>=0)++count;}while(batch&&id>=0);  // batch = keep assigning until no job or rider is left
        return count?"Assigned "+std::to_string(count)+" shipment(s)":"No eligible job: check riders, capacities or open roads";}
    void cancel(int id){auto&p=parcels.at(id);require(p.status=="Queued","Only queued bookings can be cancelled");p.status="Cancelled";event(p,"Cancelled before dispatch");log("Cancelled KHI-"+std::to_string(id));}
    // Each step moves every busy rider by one zone
    // ==========================================
    // Simulation Step, Controls & Multi-Stop
    // ==========================================
    void finish(Parcel&p,Rider&r){p.status="Delivered";r.parcel=-1;++r.deliveries;event(p,"Delivered at "+graph.zones[p.to].name);log("Delivered KHI-"+std::to_string(p.id));}  // marks the parcel delivered and frees the rider
    string advance(){++step;int moved=0,blocked=0,delivered=0;  // one simulation step
        for(auto&r:riders)if(r.parcel!=-1){auto&p=parcels.at(r.parcel);int target=p.status=="Picking up"?p.from:p.to;  // go to pickup first, then to the destination
            auto route=graph.search(r.zone,target,"dijkstra",true);  // route is found again, so road changes take effect
            if(route.path.empty()){++blocked;continue;}  // no open route: the rider waits
            if(route.path.size()>1){int next=route.path[1];r.km+=graph.edges[graph.edgeBetween(r.zone,next)].km;r.zone=next;++moved;}  // move to the next zone on the path
            if(r.zone==target){if(p.status=="Picking up"){p.status="In transit";event(p,"Collected at "+graph.zones[p.from].name);}  // arrived: collect the parcel or deliver it
                else{finish(p,r);++delivered;}}
        }
        string message="Step "+std::to_string(step)+": "+std::to_string(moved)+" rider hops, "+std::to_string(delivered)+" delivered, "+std::to_string(blocked)+" blocked";log(message);return message;
    }
    void road(int id,bool closed,double traffic){require(id>=0&&id<int(graph.edges.size()),"Unknown road");require(std::isfinite(traffic)&&traffic>=1&&traffic<=3,"Traffic multiplier must be 1-3");  // close, open or slow down a road
        auto&e=graph.edges[id];e.closed=closed;e.traffic=traffic;log("Road "+graph.zones[e.a].name+" / "+graph.zones[e.b].name+": "+(closed?"closed":"open")+", traffic x"+std::to_string(traffic));}
    void availability(int id,bool online){require(id>=0&&id<int(riders.size()),"Unknown rider");require(riders[id].parcel==-1,"An assigned rider cannot go offline");riders[id].online=online;log(riders[id].name+(online?" is online":" is offline"));}  // a busy rider cannot go offline
    string multiStop(int start,vector<int> stops,bool time)const {  // visits several stops, nearest one first (greedy)
        graph.valid(start);require(!stops.empty()&&stops.size()<=8,"Choose 1-8 unique delivery stops");
        vector<int> seen;for(int s:stops){graph.valid(s);require(s!=start&&std::find(seen.begin(),seen.end(),s)==seen.end(),"Stops must be unique and differ from origin");seen.push_back(s);}
        Route result;result.cost=0;result.path.push_back(start);vector<int>order;int current=start;
        while(!stops.empty()){int selected=-1;Route best;for(int i=0;i<int(stops.size());++i){auto r=graph.search(current,stops[i],"dijkstra",time);if(r.cost<best.cost){best=r;selected=i;}}  // find the nearest remaining stop
            require(selected>=0,"At least one delivery stop is unreachable");current=stops[selected];order.push_back(current);stops.erase(stops.begin()+selected);
            result.path.insert(result.path.end(),best.path.begin()+1,best.path.end());result.km+=best.km;result.minutes+=best.minutes;result.cost+=best.cost;result.expansions+=best.expansions;result.relaxations+=best.relaxations;
        }
        std::ostringstream o;o<<"{\"route\":"<<graph.routeJson(result)<<",\"order\":[";for(std::size_t i=0;i<order.size();++i){if(i)o<<',';o<<order[i];}return o.str()+"]}";
    }

    // ==========================================
    // MergeSort Ordering
    // ==========================================
    vector<const Parcel*> ordered(const string& sort="newest")const{  // sorted shipment list, using our merge sort
        auto values=parcels.values();dsa::mergeSort(values,[&](const Parcel*a,const Parcel*b){
            if(sort=="priority")return effective(*a)==effective(*b)?a->id<b->id:effective(*a)>effective(*b);  // highest priority first
            if(sort=="fare")return a->fare==b->fare?a->id<b->id:a->fare>b->fare;  // highest fare first
            return a->id>b->id;  // newest first
        });return values;
    }

    // ==========================================
    // Snapshot, Restore & JSON State
    // ==========================================
    string snapshot()const {  // writes the whole system as text, for saving and undo
        std::ostringstream o;o<<std::setprecision(17)<<"RAFTAAR_PRO_2 "<<nextId<<' '<<step<<' '<<aging<<'\n';
        o<<graph.edges.size()<<'\n';for(auto&e:graph.edges)o<<e.closed<<' '<<e.traffic<<'\n';
        o<<riders.size()<<'\n';for(auto&r:riders)o<<std::quoted(r.name)<<' '<<r.zone<<' '<<r.parcel<<' '<<r.capacity<<' '<<r.km<<' '<<r.deliveries<<' '<<r.online<<'\n';
        auto values=ordered();o<<values.size()<<'\n';for(auto*p:values){o<<p->id<<' '<<p->from<<' '<<p->to<<' '<<p->priority<<' '<<p->rider<<' '<<p->bookedStep<<' '<<p->weight<<' '<<p->fare<<' '<<std::quoted(p->customer)<<' '<<std::quoted(p->phone)<<' '<<std::quoted(p->status)<<' '<<p->history.size()<<'\n';for(auto&h:p->history)o<<std::quoted(h.time)<<' '<<std::quoted(h.text)<<'\n';}
        o<<audit.size()<<'\n';for(auto&h:audit)o<<std::quoted(h.time)<<' '<<std::quoted(h.text)<<'\n';return o.str();
    }
    static Engine restore(const string& text) {  // rebuilds the system from saved text and checks it
        Engine e;std::istringstream in(text);string magic;in>>magic>>e.nextId>>e.step>>e.aging;
        require(magic=="RAFTAAR_PRO_2"&&e.nextId>=1001&&e.step>=0,"Invalid save header");
        auto count=[&](std::size_t max){std::size_t n=0;in>>n;require(bool(in)&&n<=max,"Invalid save count");return n;};
        require(count(100)==e.graph.edges.size(),"Saved network does not match this version");  // the save must have the same roads
        for(auto&x:e.graph.edges){in>>x.closed>>x.traffic;require(x.traffic>=1&&x.traffic<=3,"Invalid saved traffic");}
        require(count(100)==e.riders.size(),"Invalid saved fleet");
        for(auto&r:e.riders){in>>std::quoted(r.name)>>r.zone>>r.parcel>>r.capacity>>r.km>>r.deliveries>>r.online;e.graph.valid(r.zone);require(r.capacity>0&&r.capacity<=25&&r.km>=0,"Invalid saved rider");}
        auto n=count(50000);int maximum=1000;
        for(std::size_t i=0;i<n;++i){Parcel p;in>>p.id>>p.from>>p.to>>p.priority>>p.rider>>p.bookedStep>>p.weight>>p.fare>>std::quoted(p.customer)>>std::quoted(p.phone)>>std::quoted(p.status);
            e.graph.valid(p.from);e.graph.valid(p.to);require(p.id>=1001&&!e.parcels.find(p.id)&&p.from!=p.to&&p.priority>=1&&p.priority<=3&&p.weight>=0.1&&p.weight<=25&&p.fare>0&&p.bookedStep<=e.step&&p.bookedStep>=0,"Invalid saved parcel");
            require(p.status=="Queued"||p.status=="Picking up"||p.status=="In transit"||p.status=="Delivered"||p.status=="Cancelled","Invalid parcel status");
            require(p.rider>=-1&&p.rider<int(e.riders.size()),"Invalid parcel rider");
            auto h=count(10000);for(std::size_t j=0;j<h;++j){Event event;in>>std::quoted(event.time)>>std::quoted(event.text);p.history.push_back(event);}
            maximum=std::max(maximum,p.id);e.parcels.put(p.id,p);
        }
        auto h=count(250);for(std::size_t i=0;i<h;++i){Event event;in>>std::quoted(event.time)>>std::quoted(event.text);e.audit.push_back(event);}
        require(bool(in)&&e.nextId>maximum,"Truncated or inconsistent save");  // the file must be complete
        for(int i=0;i<int(e.riders.size());++i){auto&r=e.riders[i];if(r.parcel!=-1){auto*p=e.parcels.find(r.parcel);require(p&&p->rider==i&&(p->status=="Picking up"||p->status=="In transit")&&r.online&&r.capacity>=p->weight,"Inconsistent active rider");}}
        for(auto*p:e.parcels.values())if(p->status=="Picking up"||p->status=="In transit")require(p->rider>=0&&e.riders[p->rider].parcel==p->id,"Inconsistent parcel assignment");
        return e;
    }
    string parcelJson(int id)const {  // one parcel as JSON
        const auto&p=parcels.at(id);std::ostringstream o;o<<std::fixed<<std::setprecision(2);
        o<<"{\"id\":"<<p.id<<",\"from\":"<<p.from<<",\"to\":"<<p.to<<",\"priority\":"<<p.priority<<",\"effective\":"<<effective(p)<<",\"wait\":"<<step-p.bookedStep<<",\"rider\":"<<p.rider<<",\"weight\":"<<p.weight<<",\"fare\":"<<p.fare<<",\"customer\":"<<json(p.customer)<<",\"phone\":"<<json(p.phone)<<",\"status\":"<<json(p.status)<<",\"history\":[";
        for(std::size_t j=0;j<p.history.size();++j){if(j)o<<',';o<<"{\"time\":"<<json(p.history[j].time)<<",\"text\":"<<json(p.history[j].text)<<'}';}
        return o.str()+"]}";
    }
    string state(const string& sort="newest",std::size_t undoCount=0)const {  // the full system as JSON for the browser
        std::ostringstream o;o<<std::fixed<<std::setprecision(2);
        o<<"{\"version\":\"2.0\",\"step\":"<<step<<",\"aging\":"<<(aging?"true":"false")<<",\"undo\":"<<undoCount<<",\"zones\":[";
        for(std::size_t i=0;i<graph.zones.size();++i){auto&z=graph.zones[i];if(i)o<<',';o<<"{\"name\":"<<json(z.name)<<",\"x\":"<<z.x<<",\"y\":"<<z.y<<'}';}o<<"],\"edges\":[";
        for(std::size_t i=0;i<graph.edges.size();++i){auto&e=graph.edges[i];if(i)o<<',';o<<"{\"a\":"<<e.a<<",\"b\":"<<e.b<<",\"km\":"<<e.km<<",\"closed\":"<<(e.closed?"true":"false")<<",\"traffic\":"<<e.traffic<<'}';}o<<"],\"riders\":[";
        for(std::size_t i=0;i<riders.size();++i){auto&r=riders[i];if(i)o<<',';o<<"{\"name\":"<<json(r.name)<<",\"zone\":"<<r.zone<<",\"parcel\":"<<r.parcel<<",\"capacity\":"<<r.capacity<<",\"km\":"<<r.km<<",\"deliveries\":"<<r.deliveries<<",\"online\":"<<(r.online?"true":"false")<<'}';}o<<"],\"parcels\":[";
        auto values=ordered(sort);for(std::size_t i=0;i<values.size();++i){if(i)o<<',';o<<parcelJson(values[i]->id);}
        o<<"],\"queue\":[";auto q=queue();bool first=true;while(!q.empty()){auto j=q.pop();if(!first)o<<',';first=false;o<<"{\"id\":"<<j.id<<",\"priority\":"<<j.priority<<'}';}  // queue in dispatch order
        o<<"],\"heap\":[";auto heap=queue().layout();for(std::size_t i=0;i<heap.size();++i){if(i)o<<',';o<<"{\"id\":"<<heap[i].id<<",\"priority\":"<<heap[i].priority<<'}';}  // heap array for the tree drawing
        o<<"],\"hash\":{\"size\":"<<parcels.size()<<",\"capacity\":"<<parcels.capacity()<<",\"displaced\":"<<parcels.displaced()<<"},\"audit\":[";
        for(std::size_t i=0;i<audit.size();++i){if(i)o<<',';o<<"{\"time\":"<<json(audit[i].time)<<",\"text\":"<<json(audit[i].text)<<'}';}return o.str()+"]}";
    }
};
} // namespace raftaar