#include "engine.hpp"
#include "tests.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
using SOCKET=int;
#define INVALID_SOCKET (-1)
#define closesocket close
#endif
using namespace raftaar;
namespace fs=std::filesystem;
using Params=std::map<string,string>;
string decode(const string&s){string out;for(std::size_t i=0;i<s.size();++i){  // decodes text sent by the browser
    if(s[i]=='+')out+=' ';else if(s[i]=='%'){
        require(i+2<s.size(),"Malformed URL encoding");auto hex=[](char c){if(c>='0'&&c<='9')return c-'0';if(c>='A'&&c<='F')return c-'A'+10;if(c>='a'&&c<='f')return c-'a'+10;throw std::runtime_error("Invalid URL escape");};
        out+=char(hex(s[i+1])*16+hex(s[i+2]));i+=2;
    }else out+=s[i];}return out;}
Params parse(const string&s){Params out;std::istringstream in(s);string part;while(std::getline(in,part,'&')){auto p=part.find('=');if(p!=string::npos)out[decode(part.substr(0,p))]=decode(part.substr(p+1));}return out;}  // splits the form data into fields
string field(const Params&p,const string&key,const string&fallback=""){auto i=p.find(key);return i==p.end()?fallback:i->second;}  // reads one field, or a default value
int integer(const string&s){std::size_t n=0;int v=std::stoi(s,&n);require(n==s.size(),"Invalid integer");return v;}  // text to whole number, with a check
double number(const string&s){std::size_t n=0;double v=std::stod(s,&n);require(n==s.size()&&std::isfinite(v),"Invalid number");return v;}  // text to decimal number, with a check
bool parseBool(const string&s){require(s=="0"||s=="1","Boolean must be 0 or 1");return s=="1";}
void save(const Engine&e,const fs::path& path){fs::path temp=path;temp+=".tmp";std::ofstream out(temp,std::ios::binary);require(bool(out),"Cannot open save file");out<<e.snapshot();out.close();require(bool(out),"Cannot write save file");  // write a temporary file first, so a failed save cannot damage the old one
#ifdef _WIN32
    require(MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0,"Cannot commit save file");
#else
    fs::rename(temp,path);
#endif
}
string csvCell(string s){if(!s.empty()&&string("=+-@\t\r").find(s[0])!=string::npos)s="'"+s;string out="\"";for(char c:s){if(c=='"')out+='"';out+=c;}return out+'"';}  // makes text safe for the CSV file
string manifest(const Engine&e){std::ostringstream o;o<<"Tracking ID,Customer,Phone,Pickup,Destination,Service,Weight kg,Locked fare PKR,Status,Rider\r\n";  // builds the CSV export
    for(auto*p:e.ordered()){o<<"KHI-"<<p->id<<','<<csvCell(p->customer)<<','<<csvCell(p->phone)<<','<<csvCell(e.graph.zones[p->from].name)<<','<<csvCell(e.graph.zones[p->to].name)<<','<<p->priority<<','<<p->weight<<','<<p->fare<<','<<csvCell(p->status)<<','<<csvCell(p->rider<0?"":e.riders[p->rider].name)<<"\r\n";}return o.str();}
int main(int argc,char**argv){try{
    fs::path root=fs::absolute(argv[0]).parent_path();fs::path data=root/"raftaar-pro.data";int port=8765;  // default save file and port
    for(int i=1;i<argc;++i){string arg=argv[i];if(arg=="--test"){tests();return 0;}  // only run the tests
        if(arg=="--port"&&i+1<argc)port=integer(argv[++i]);else if(arg=="--data"&&i+1<argc)data=fs::absolute(argv[++i]);else throw std::runtime_error("Usage: raftaar_pro [--test] [--port 8765] [--data path]");}
    require(port>=1024&&port<=65535,"Port must be 1024-65535");Engine engine;
    if(fs::exists(data)){std::ifstream in(data,std::ios::binary);require(bool(in),"Cannot read saved data");engine=Engine::restore(string(std::istreambuf_iterator<char>(in),{}));}  // continue from the saved data
    else{engine.seed();save(engine,data);}dsa::Stack<string> undo;  // first run: load the demo data; undo is our own stack
#ifdef _WIN32
    WSADATA w;require(WSAStartup(MAKEWORD(2,2),&w)==0,"Winsock initialization failed");
#endif
    SOCKET server=socket(AF_INET,SOCK_STREAM,0);require(server!=INVALID_SOCKET,"Socket initialization failed");
#ifdef _WIN32
    int exclusive=1;setsockopt(server,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(char*)&exclusive,sizeof(exclusive));
#else
    int reuse=1;setsockopt(server,SOL_SOCKET,SO_REUSEADDR,&reuse,sizeof(reuse));
#endif
    sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(static_cast<unsigned short>(port));addr.sin_addr.s_addr=inet_addr("127.0.0.1");  // 127.0.0.1 = only this computer can connect
    require(bind(server,(sockaddr*)&addr,sizeof(addr))==0&&listen(server,16)==0,"Port unavailable. Close the previous server or choose --port 8876");
    std::cout<<"RAFTAAR PRO 2.0 | C++17 DSA engine\nhttp://127.0.0.1:"<<port<<"\nData: "<<data.string()<<"\n"<<std::flush;
    while(true){SOCKET client=accept(server,nullptr,nullptr);if(client==INVALID_SOCKET)continue;  // wait for the browser, one request at a time
#ifdef _WIN32
        DWORD timeout=3000;setsockopt(client,SOL_SOCKET,SO_RCVTIMEO,(char*)&timeout,sizeof(timeout));setsockopt(client,SOL_SOCKET,SO_SNDTIMEO,(char*)&timeout,sizeof(timeout));
#else
        timeval timeout{3,0};setsockopt(client,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));setsockopt(client,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof(timeout));
#endif
        string responseBody,type="application/json; charset=utf-8",status="200 OK",extra;
        try{
            string request;char buffer[4096];std::size_t headerEnd=string::npos;
            while((headerEnd=request.find("\r\n\r\n"))==string::npos){int n=recv(client,buffer,sizeof(buffer),0);require(n>0,"Incomplete HTTP headers");request.append(buffer,n);require(request.size()<=32768,"Request headers too large");}
            std::istringstream header(request.substr(0,headerEnd));string method,target,version;header>>method>>target>>version;require(version=="HTTP/1.1"||version=="HTTP/1.0","Invalid HTTP request");
            string line;std::getline(header,line);std::map<string,string> headers;
            while(std::getline(header,line)){auto pos=line.find(':');if(pos==string::npos)continue;string key=line.substr(0,pos),val=line.substr(pos+1);for(char&c:key)c=char(std::tolower(static_cast<unsigned char>(c)));while(!val.empty()&&val.front()==' ')val.erase(val.begin());if(!val.empty()&&val.back()=='\r')val.pop_back();headers[key]=val;}
            require(method=="GET"||method=="POST","Only GET and POST are supported");
            int length=headers.count("content-length")?integer(headers["content-length"]):0;require(length>=0&&length<=8192,"Request body too large");
            while(request.size()-headerEnd-4<std::size_t(length)){int n=recv(client,buffer,sizeof(buffer),0);require(n>0,"Incomplete HTTP body");request.append(buffer,n);}
            auto split=target.find('?');string path=target.substr(0,split);Params p=parse(split==string::npos?"":target.substr(split+1));
            if(method=="POST") {
                if(headers.count("origin"))require(headers["origin"]=="http://127.0.0.1:"+std::to_string(port)||headers["origin"]=="http://localhost:"+std::to_string(port),"Unexpected request origin");
                auto form=parse(request.substr(headerEnd+4,length));for(auto&kv:form)p[kv.first]=kv.second;
            }
            if(path=="/api/health")responseBody="{\"version\":\"2.0\",\"status\":\"ready\"}";
            else if(path=="/api/state")responseBody=engine.state(field(p,"sort","newest"),undo.size());  // full system as JSON
            else if(path=="/api/track")responseBody=engine.parcelJson(integer(field(p,"id")));  // hash table search by tracking ID
            else if(path=="/api/route")responseBody=engine.graph.routeJson(engine.graph.search(integer(field(p,"from")),integer(field(p,"to")),field(p,"algorithm","dijkstra"),field(p,"metric")=="time"));  // route search
            else if(path=="/api/compare")responseBody=engine.graph.compare(integer(field(p,"from")),integer(field(p,"to")),field(p,"metric")=="time");  // compare Dijkstra, BFS and Bellman-Ford
            else if(path=="/api/multistop"){vector<int> stops;std::istringstream in(field(p,"stops"));string item;while(std::getline(in,item,','))stops.push_back(integer(item));responseBody=engine.multiStop(integer(field(p,"from")),stops,field(p,"metric")=="time");}
            else if(path=="/api/export"){responseBody=manifest(engine);type="text/csv; charset=utf-8";extra="Content-Disposition: attachment; filename=raftaar-manifest.csv\r\n";}
            else if(path=="/"||path=="/index.html"){std::ifstream f(root/"index.html",std::ios::binary);require(bool(f),"Dashboard file is missing");responseBody=string(std::istreambuf_iterator<char>(f),{});type="text/html; charset=utf-8";}
            else if(path=="/api/book"||path=="/api/dispatch"||path=="/api/advance"||path=="/api/cancel"||path=="/api/road"||path=="/api/rider"||path=="/api/aging"||path=="/api/undo"){  // every request here changes the system
                require(method=="POST","Use POST for changes");string before=engine.snapshot();auto previousUndo=undo;string message;  // copy of the system before the change
                try{
                    if(path=="/api/book"){int id=engine.book(field(p,"name"),field(p,"phone"),integer(field(p,"from")),integer(field(p,"to")),integer(field(p,"priority")),number(field(p,"weight")));message="Booked KHI-"+std::to_string(id);}
                    else if(path=="/api/dispatch")message=engine.dispatch(field(p,"batch")=="1");
                    else if(path=="/api/advance")message=engine.advance();
                    else if(path=="/api/cancel"){engine.cancel(integer(field(p,"id")));message="Booking cancelled";}
                    else if(path=="/api/road"){engine.road(integer(field(p,"id")),parseBool(field(p,"closed")),number(field(p,"traffic")));message="Road conditions saved; future hops recalculate";}
                    else if(path=="/api/rider"){engine.availability(integer(field(p,"id")),parseBool(field(p,"online")));message="Rider availability saved";}
                    else if(path=="/api/aging"){engine.aging=parseBool(field(p,"enabled"));engine.log(engine.aging?"Priority aging enabled":"Priority aging disabled");message="Priority aging updated";}
                    else{int highWater=engine.nextId;engine=Engine::restore(undo.pop());engine.nextId=std::max(engine.nextId,highWater);engine.log("Undid the last operation in this session");message="Last operation restored";}  // undo: pop the last copy and restore it
                    save(engine,data);  // save after every change
                    if(path!="/api/undo"){if(undo.size()>=30){dsa::Stack<string> trimmed;vector<string> entries;while(!undo.empty())entries.push_back(undo.pop());for(int i=int(entries.size())-2;i>=0;--i)trimmed.push(entries[i]);undo=std::move(trimmed);}undo.push(before);}  // keep only the last 30 copies, then push the new one
                }catch(...){engine=Engine::restore(before);undo=std::move(previousUndo);throw;}  // if anything fails, go back to the old state
                responseBody="{\"message\":"+json(message)+"}";
            }else{status="404 Not Found";responseBody="{\"error\":\"Endpoint not found\"}";}
        }catch(const std::exception&e){status="400 Bad Request";responseBody="{\"error\":"+json(e.what())+"}";}  // errors are sent to the browser, so the program keeps running
        string response="HTTP/1.1 "+status+"\r\nContent-Type: "+type+"\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n"+extra+"Content-Length: "+std::to_string(responseBody.size())+"\r\n\r\n"+responseBody;
        std::size_t sent=0;while(sent<response.size()){int n=send(client,response.data()+sent,int(response.size()-sent),0);if(n<=0)break;sent+=n;}closesocket(client);
    }
}catch(const std::exception&e){std::cerr<<"RAFTAAR: "<<e.what()<<'\n';return 1;}}
