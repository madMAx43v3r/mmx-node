#pragma once

#include <mmx/Transaction.hxx>
#include <vnx/vnx.h>

namespace mmx {
namespace webapi {

// JSON arrays arrive as lists of variants. A vnx::Buffer needs a typed
// byte list, and passing a hex string to a vector would produce one byte.
inline std::vector<uint8_t> json_bytes(const vnx::Variant& value)
{
	if(value.is_string()) {
		return vnx::from_hex_string(value.to_string_value());
	}
	if(!value.is_array()) {
		throw std::invalid_argument("expected hex or a byte array");
	}
	const auto items = value.to<std::vector<vnx::Variant>>();
	std::vector<uint8_t> bytes;
	bytes.reserve(items.size());
	for(const auto& item : items) {
		if(!(item.is_ulong() || item.is_long()) || item.to<uint64_t>() > 255) {
			throw std::invalid_argument("invalid byte");
		}
		bytes.push_back(item.to<uint8_t>());
	}
	return bytes;
}

inline void read_transaction(Transaction& tx, const vnx::Object& obj)
{
	if(obj["deploy"].is_object()) {
		auto deploy = obj["deploy"].to_object();
		const auto type = deploy["__type"].to_string_value();
		if(type == "mmx.contract.WebData" || type == "mmx.contract.Binary") {
			const auto convert = [&](const std::string& name) {
				auto it = deploy.field.find(name);
				if(it != deploy.field.end()) {
					it->second = json_bytes(it->second);
				}
			};
			if(type == "mmx.contract.WebData") {
				convert("payload");
			} else {
				convert("binary");
				convert("constant");
			}
			auto normalized = obj;
			normalized["deploy"] = deploy;
			tx.from_object(normalized);
			return;
		}
	}
	tx.from_object(obj);
}

} // namespace webapi
} // namespace mmx
