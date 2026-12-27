// Exercise the same JSON -> Variant -> typed transaction path as WebAPI.
#include "../src/webapi_transaction.hpp"
#include <mmx/contract/Binary.hxx>
#include <mmx/contract/Executable.hxx>
#include <mmx/contract/WebData.hxx>

namespace {
std::shared_ptr<mmx::Transaction> parse(const std::string& text)
{
	vnx::Object obj;
	vnx::from_string(text, obj);
	auto tx = mmx::Transaction::create();
	mmx::webapi::read_transaction(*tx, obj);
	return tx;
}

void check(bool condition)
{
	if(!condition) {
		throw std::logic_error("transaction byte conversion failed");
	}
}
}

int main()
{
	const auto web = [](const std::string& payload) {
		return parse(R"({"deploy":{"__type":"mmx.contract.WebData","mime_type":"image/svg+xml","payload":)" + payload + "}}");
	};
	const auto hex = web(R"("00abFF")");
	const auto array = web("[0,171,255]");
	const auto art = std::dynamic_pointer_cast<const mmx::contract::WebData>(hex->deploy);
	check(art && art->mime_type == "image/svg+xml");
	check(art->payload.as_string() == std::string("\0\xAB\xFF", 3));
	check(hex->calc_hash() == array->calc_hash());
	const auto large = web("\"" + std::string(192 * 1024, 'A') + "\"");
	check(std::dynamic_pointer_cast<const mmx::contract::WebData>(large->deploy)->payload.size() == 96 * 1024);
	for(const auto bad : {"[256]", "[-1]", "[1.5]", "[true]", "[\"2\"]", "{}", "\"ABC\"", "\"xx\""}) {
		bool rejected = false;
		try {
			web(bad);
		} catch(const std::exception&) {
			rejected = true;
		}
		check(rejected);
	}
	const auto binary = parse(R"({"deploy":{"__type":"mmx.contract.Binary","binary":"ff0100","constant":"AB"}})");
	const auto legacy = parse(R"({"deploy":{"__type":"mmx.contract.Binary","binary":[255,1,0],"constant":[171]}})");
	const auto code = std::dynamic_pointer_cast<const mmx::contract::Binary>(binary->deploy);
	check(code && code->binary == std::vector<uint8_t>({255, 1, 0}));
	check(code->constant == std::vector<uint8_t>({171}));
	check(binary->calc_hash() == legacy->calc_hash());
	const auto executable = parse(R"({"deploy":{"__type":"mmx.contract.Executable","init_args":["00ff",{"payload":"invalid hex"}]}})");
	const auto instance = std::dynamic_pointer_cast<const mmx::contract::Executable>(executable->deploy);
	check(instance && instance->init_args.at(0).to_string_value() == "00ff");
	check(instance->init_args.at(1).to_object()["payload"].to_string_value() == "invalid hex");
}
