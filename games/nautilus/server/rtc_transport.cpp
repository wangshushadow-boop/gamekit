#include "rtc_transport.hpp"
#include <cstdlib>
#include <stdexcept>
#include <zlib.h>
namespace nautilus::lan {
RtcListener::RtcListener(const char* address,int port):pending_(std::make_shared<Pending>()),
    server_([&]{rtc::WebSocketServer::Configuration config;
        if(port<1 || port>65535)throw std::invalid_argument("信令端口无效");
        config.port=static_cast<uint16_t>(port);config.bindAddress=address;
        config.maxMessageSize=65536;return config;}()){
    server_.onClient([queue=pending_](std::shared_ptr<rtc::WebSocket> socket){
        std::lock_guard lock(queue->mutex);
        if(queue->sockets.size()<64)queue->sockets.push_back(std::move(socket));
        else socket->close();
    });
}
RtcListener::~RtcListener(){server_.stop();}
std::shared_ptr<rtc::WebSocket> RtcListener::accept(){
    std::lock_guard lock(pending_->mutex);
    if(pending_->sockets.empty())return {};
    auto socket=std::move(pending_->sockets.front());pending_->sockets.pop_front();return socket;
}
bool RtcWire::negotiate(const std::array<std::string,2>& tickets, const char* address){
    if(signal->isClosed())return false;
    for(unsigned i=0;i<32;++i){
        auto input=signal->receive();if(!input)break;
        if(!pc){
            const auto* bytes=std::get_if<rtc::binary>(&*input);
            if(!bytes || bytes->size()>512)return false;
            const auto* packet=net::read({reinterpret_cast<const uint8_t*>(bytes->data()),bytes->size()});
            const auto* login=packet?packet->body_as_Login():nullptr;
            if(!login)return false;
            ticket=login->ticket()->str();credential=login->credential()->str();
            if((ticket!=tickets[0]&&ticket!=tickets[1])||credential.size()!=64||
               credential.find_first_not_of("0123456789abcdef")!=std::string::npos)return false;
            rtc::Configuration config;config.disableAutoNegotiation=true;config.maxMessageSize=net::max_packet;
            // WSL 的 localhost 转发只覆盖 TCP 信令。认证后 ICE 还需在虚拟网卡上收集 UDP 候选。
            const bool wsl_local=std::string_view(address)=="127.0.0.1" && std::getenv("WSL_DISTRO_NAME");
            if(!wsl_local && std::string_view(address)!="0.0.0.0" && std::string_view(address)!="::")
                config.bindAddress=address;
            pc=std::make_shared<rtc::PeerConnection>(config);
            rtc::DataChannelInit options;options.id=0;options.negotiated=true;
            control=pc->createDataChannel("control",options);
            options.id=1;options.reliability.unordered=true;options.reliability.maxRetransmits=0;
            motion=pc->createDataChannel("motion",options);
            signal->send("ready");continue;
        }
        auto* text=std::get_if<std::string>(&*input);
        if(!text)return false;
        if(text->starts_with("offer\n")&&!pc->remoteDescription()){
            pc->setRemoteDescription(rtc::Description(text->substr(6),"offer"));
            pc->setLocalDescription(rtc::Description::Type::Answer);
        }else if(text->starts_with("ice\n")&&pc->remoteDescription()){
            pc->addRemoteCandidate(rtc::Candidate(text->substr(4),"0"));
        }else return false;
    }
    if(pc && !answered && pc->gatheringState()==rtc::PeerConnection::GatheringState::Complete){
        if(auto sdp=pc->localDescription()){signal->send("answer\n"+std::string(*sdp));answered=true;}
    }
    return !pc || (pc->state()!=rtc::PeerConnection::State::Failed && pc->state()!=rtc::PeerConnection::State::Closed);
}
void RtcWire::frame(const std::vector<uint8_t>& raw){
    flatbuffers::FlatBufferBuilder b;
    if(raw.size()>net::max_packet)throw std::runtime_error("世界快照过大");
    uLongf size=compressBound(raw.size());
    std::vector<uint8_t> compressed(size);
    if(compress2(compressed.data(),&size,raw.data(),raw.size(),Z_BEST_SPEED)!=Z_OK)
        throw std::runtime_error("世界快照压缩失败");
    net::finish(b,net::Payload::WorldFrame,net::CreateWorldFrame(b,b.CreateVector(compressed.data(),size),raw.size()).Union());
    if(b.GetSize()>net::max_packet)throw std::runtime_error("世界快照过大");
    constexpr uint32_t chunk=8192;
    if(b.GetSize()<=chunk){send(*control,b);return;}
    for(uint32_t at=0;at<b.GetSize();at+=chunk){
        flatbuffers::FlatBufferBuilder part;
        auto bytes=part.CreateVector(b.GetBufferPointer()+at,std::min(chunk,b.GetSize()-at));
        net::finish(part,net::Payload::Fragment,net::CreateFragment(part,b.GetSize(),at,bytes).Union());
        send(*control,part);
    }
}
}
