#include "transport/transport.hpp"
#include "transport/td_transport.hpp"
#include "transport/raw_mtproto_transport.hpp"
#include <stdexcept>
namespace tc {
std::unique_ptr<Transport> TransportFactory::create() const {
    switch (kind_) {
    case TransportKind::TdLib: return std::make_unique<TdTransport>();
    case TransportKind::RawMtProto: return std::make_unique<RawMtProtoTransport>();
    }
    throw std::invalid_argument("Unknown transport");
}
}
