/*
 * mmx_tests.cpp
 *
 *  Created on: Dec 16, 2022
 *      Author: mad
 */

#include <mmx/skey_t.hpp>
#include <mmx/addr_t.hpp>
#include <mmx/uint128.hpp>
#include <mmx/fixed128.hpp>
#include <mmx/tree_hash.h>
#include <mmx/write_bytes.h>
#include <mmx/mnemonic.h>
#include <mmx/utils.h>

#include <mmx/ChainParams.hxx>
#include <mmx/Transaction.hxx>
#include <mmx/contract/Data.hxx>
#include <mmx/contract/Binary.hxx>
#include <mmx/contract/MultiSig.hxx>
#include <mmx/contract/Executable.hxx>
#include <mmx/contract/WebData.hxx>
#include <mmx/contract/MultiSig.hxx>
#include <mmx/operation/Execute.hxx>
#include <mmx/solution/MultiSig.hxx>
#include <mmx/solution/PubKey.hxx>

#include <mmx/ProofOfSpaceOG.hxx>
#include <mmx/pos/verify.h>

#include <vnx/vnx.h>
#include <vnx/test/Test.h>

#include <map>
#include <iostream>
#include <limits>
#include <random>

void expect_throw(const std::function<void()>& code)
{
	bool did_throw = false;
	try {
		code();
	} catch(...) {
		did_throw = true;
	}
	if(!did_throw) {
		throw std::logic_error("expected failure");
	}
}

using namespace mmx;


int main(int argc, char** argv)
{
	mmx::secp256k1_init();

	vnx::test::init("mmx");

	VNX_TEST_BEGIN("memhash xbits limit")
	{
		for(const int xbits : {31, 32}) {
			std::string error;
			try {
				mmx::pos::compute({}, nullptr, hash_t(), 32, xbits);
			} catch(const std::logic_error& ex) {
				error = ex.what();
			}
			vnx::test::expect(error, std::string("invalid xbits"));
		}
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("uint128")
	{
		vnx::test::expect(uint128().to_double(), 0);
		vnx::test::expect(uint128(11).to_double(), 11);
		vnx::test::expect(uint128(1123456).to_double(), 1123456);
		vnx::test::expect((uint128(256) / 1).lower(), 256u);
		vnx::test::expect((uint128(256) / 2).lower(), 128u);
		vnx::test::expect((uint128(256) / 4).lower(), 64u);
		vnx::test::expect((uint128(256) / 8).lower(), 32u);
		vnx::test::expect((uint128(256) / 16).lower(), 16u);
		vnx::test::expect(vnx::Variant(uint128((uint128_1 << 127) + 3)).to<uint128>(), uint128((uint128_1 << 127) + 3));
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("deployment JSON")
	{
		const auto hex = vnx::from_string<Transaction>(R"({"deploy":{"__type":"mmx.contract.WebData","payload":"00abFF"}})");
		const auto list = vnx::from_string<Transaction>(R"({"deploy":{"__type":"mmx.contract.WebData","payload":[0,171,255]}})");
		const auto data = std::dynamic_pointer_cast<const contract::WebData>(hex.deploy);
		vnx::test::expect(bool(data), true);
		vnx::test::expect(data->payload.as_string(), std::string("\0\xAB\xFF", 3));
		vnx::test::expect(hex.calc_hash(), list.calc_hash());
	}
	{
		const auto hex = vnx::from_string<Transaction>(R"({"deploy":{"__type":"mmx.contract.Binary","binary":"FF0100","constant":"ab"}})");
		const auto list = vnx::from_string<Transaction>(R"({"deploy":{"__type":"mmx.contract.Binary","binary":[255,1,0],"constant":[171]}})");
		const auto binary = std::dynamic_pointer_cast<const contract::Binary>(hex.deploy);
		vnx::test::expect(bool(binary), true);
		vnx::test::expect(binary->binary, std::vector<uint8_t>({255, 1, 0}));
		vnx::test::expect(binary->constant, std::vector<uint8_t>({171}));
		vnx::test::expect(hex.calc_hash(), list.calc_hash());
	}
	{
		const auto tx = vnx::from_string<Transaction>(R"({"deploy":{"__type":"mmx.contract.Executable","init_args":["00ff",{"payload":"text"}]}})");
		const auto contract = std::dynamic_pointer_cast<const mmx::contract::Executable>(tx.deploy);
		vnx::test::expect(bool(contract), true);
		vnx::test::expect(contract->init_args.at(0).to_string_value(), "00ff");
		vnx::test::expect(contract->init_args.at(1).to_object()["payload"].to_string_value(), "text");
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("optional string JSON")
	{
		const auto output = vnx::from_string<txout_t>("{\"memo\": \"hello world\"}");
		vnx::test::expect(bool(output.memo), true);
		vnx::test::expect(*output.memo, "hello world");
	}
	{
		const auto tx = vnx::from_string<Transaction>("{\"outputs\": [{\"memo\": \"hello world\"}]}");
		vnx::test::expect(tx.outputs.size(), size_t(1));
		vnx::test::expect(bool(tx.outputs[0].memo), true);
		vnx::test::expect(*tx.outputs[0].memo, "hello world");
	}
	{
		const auto params = ChainParams::create();
		const auto without_memo = vnx::from_string<Transaction>(
				"{\"inputs\": [{}], \"outputs\": [{}]}");
		const auto with_memo = vnx::from_string<Transaction>(
				"{\"inputs\": [{\"memo\": \"hello world\"}], "
				"\"outputs\": [{\"memo\": \"hello world\"}]}");
		vnx::test::expect(
				with_memo.calc_cost(params) - without_memo.calc_cost(params),
				2 * params->min_txfee_memo);
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("hash_t")
	{
		vnx::test::expect(hash_t().to_string(), "0000000000000000000000000000000000000000000000000000000000000000");
		vnx::test::expect(hash_t(std::string()).to_string(), "E3B0C44298FC1C149AFBF4C8996FB92427AE41E4649B934CA495991B7852B855");
		vnx::test::expect(hash_t::empty().to_string(), "E3B0C44298FC1C149AFBF4C8996FB92427AE41E4649B934CA495991B7852B855");
		vnx::test::expect(hash_t() < hash_t(), false);
		vnx::test::expect(hash_t() > hash_t(), false);
		vnx::test::expect(hash_t() < hash_t("1"), true);
		vnx::test::expect(hash_t() > hash_t("1"), false);
		vnx::test::expect(hash_t("1") > hash_t(), true);
		vnx::test::expect(hash_t("1") < hash_t(), false);
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("addr_t")
	{
		std::map<std::pair<addr_t, addr_t>, uint128> balance;
		balance[std::make_pair(addr_t(std::string("mmx17uuqmktq33mmh278d3nlqy0mrgw9j2vtg4l5vrte3m06saed9yys2q5hrf")), addr_t())] = 1337;

		vnx::test::expect(balance[std::make_pair(addr_t(std::string("mmx17uuqmktq33mmh278d3nlqy0mrgw9j2vtg4l5vrte3m06saed9yys2q5hrf")), addr_t())], 1337);
		vnx::test::expect(balance[std::make_pair(addr_t(std::string("mmx1hfyq6t2jartw9f8fkkertepxef0f8egegd3m438ndfttrlhzzmks7c99tv")), addr_t())], 0);
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("fixed128")
	{
		vnx::test::expect(fixed128().to_amount(0), 0);
		vnx::test::expect(fixed128().to_amount(6), 0);
		vnx::test::expect(fixed128(1).to_amount(0), 1);
		vnx::test::expect(fixed128(11).to_amount(6), 11000000);
		vnx::test::expect(fixed128(111, 3).to_string(), "0.111");
		vnx::test::expect(fixed128(1111, 3).to_string(), "1.111");
		vnx::test::expect(fixed128(1.1).to_amount(1), 11);
		vnx::test::expect(fixed128(1.01).to_amount(4), 10100);
		vnx::test::expect(fixed128(1.001).to_amount(4), 10010);
		vnx::test::expect(fixed128(1.0001).to_amount(4), 10001);
		vnx::test::expect(fixed128(1.00001).to_amount(6), 1000010);
		vnx::test::expect(fixed128(1.000001).to_amount(6), 1000001);
		vnx::test::expect(fixed128("1").to_amount(0), 1);
		vnx::test::expect(fixed128("1.").to_amount(0), 1);
		vnx::test::expect(fixed128("1.0").to_amount(0), 1);
		vnx::test::expect(fixed128("1.000000").to_amount(0), 1);
		vnx::test::expect(fixed128("1.2").to_amount(0), 1);
		vnx::test::expect(fixed128("1,3").to_amount(1), 13);
		vnx::test::expect(fixed128("1e1").to_amount(1), 100);
		vnx::test::expect(fixed128("1,1e0").to_amount(2), 110);
		vnx::test::expect(fixed128("1,1E2").to_amount(3), 110000);
		vnx::test::expect(fixed128("1,4E-1").to_amount(2), 14);
		vnx::test::expect(fixed128("123.000000").to_amount(6), 123000000);
		vnx::test::expect(fixed128("123.000001").to_amount(6), 123000001);
		vnx::test::expect(fixed128("123.000011").to_amount(6), 123000011);
		vnx::test::expect(fixed128("0123.012345").to_amount(6), 123012345);
		vnx::test::expect(fixed128("0123.1123456789").to_amount(6), 123112345);
		vnx::test::expect(fixed128("1.1").to_string(), "1.1");
		vnx::test::expect(fixed128("1.01").to_string(), "1.01");
		vnx::test::expect(fixed128("1.000001").to_string(), "1.000001");
		vnx::test::expect(fixed128("1.0123456789").to_string(), "1.0123456789");
		vnx::test::expect(fixed128("1.200").to_string(), "1.2");
		vnx::test::expect(fixed128("001.3").to_string(), "1.3");
		vnx::test::expect(fixed128("1.4").to_value(), 1.4);
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("to_amount()")
	{
		vnx::test::expect<uint128, uint128>(mmx::to_amount(1.0, int(0)), 1);
		vnx::test::expect<uint128, uint128>(mmx::to_amount(1337.0, int(0)), 1337);
		vnx::test::expect<uint128, uint128>(mmx::to_amount(1337.1337, int(4)), 13371337);
		vnx::test::expect<uint128, uint128>(mmx::to_amount(1337.1337, int(6)), 1337133700);
		vnx::test::expect<uint128, uint128>(mmx::to_amount(1180591620717411303424.0, int(0)), uint128_1 << 70);
		vnx::test::expect<uint128, uint128>(mmx::to_amount(10, int(18)), 10000000000000000000ull);
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("calc_tree_hash()")
	{
		std::vector<hash_t> list;
		auto hash = mmx::calc_btree_hash(list);
		vnx::test::expect(hash, hash_t());

		for(int i = 0; i < 1000; ++i) {
			list.push_back(hash_t(std::to_string(i)));
			auto next = mmx::calc_btree_hash(list);
			vnx::test::expect(next != hash, true);
			hash = next;
		}
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("is_json()")
	{
		vnx::test::expect(is_json(vnx::Variant()), true);
		vnx::test::expect(is_json(vnx::Variant(nullptr)), true);
		vnx::test::expect(is_json(vnx::Variant(false)), true);
		vnx::test::expect(is_json(vnx::Variant(true)), true);
		vnx::test::expect(is_json(vnx::Variant(1)), true);
		vnx::test::expect(is_json(vnx::Variant(1 << 16)), true);
		vnx::test::expect(is_json(vnx::Variant(uint64_t(1) << 32)), true);
		vnx::test::expect(is_json(vnx::Variant(-1)), true);
		vnx::test::expect(is_json(vnx::Variant(-256)), true);
		vnx::test::expect(is_json(vnx::Variant(-65536)), true);
		vnx::test::expect(is_json(vnx::Variant(-4294967296)), true);
		vnx::test::expect(is_json(vnx::Variant("")), true);
		vnx::test::expect(is_json(vnx::Variant("test")), true);
		vnx::test::expect(is_json(vnx::Variant(std::vector<vnx::Variant>{})), true);
		vnx::test::expect(is_json(vnx::Variant(std::vector<vnx::Variant>{vnx::Variant(1337), vnx::Variant("test")})), true);
		vnx::test::expect(is_json(vnx::Variant(vnx::Object())), true);
		vnx::test::expect(is_json(vnx::Variant(vnx::Object({{"test", vnx::Variant(1337)}, {"test1", vnx::Variant("test")}}))), true);

		vnx::test::expect(is_json(vnx::Variant(std::array<int16_t, 10>())), false);
		vnx::test::expect(is_json(vnx::Variant(std::vector<uint32_t>{1, 2, 3})), false);
		vnx::test::expect(is_json(vnx::Variant(std::map<std::string, uint32_t>())), false);
		vnx::test::expect(is_json(vnx::Variant(std::vector<vnx::Variant>{vnx::Variant(std::vector<uint32_t>{1, 2, 3})})), false);
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("Contract::num_bytes()")
	{
		auto params = mmx::ChainParams::create();
		params->min_txfee_byte = 100;
		const std::string str(1024 * 1024, 'A');
		{
			auto tmp = mmx::contract::Data::create();
			tmp->value = str;
			vnx::test::expect(tmp->num_bytes() > str.size(), true);
			vnx::test::expect(tmp->calc_cost(params) > str.size() * params->min_txfee_byte, true);
		}
		{
			auto tmp = mmx::contract::WebData::create();
			tmp->mime_type = str;
			tmp->payload = str;
			vnx::test::expect(tmp->num_bytes() > 2 * str.size(), true);
		}
		{
			auto tmp = mmx::contract::Binary::create();
			tmp->binary.resize(str.size());
			tmp->constant.resize(str.size());
			tmp->compiler = str;
			tmp->fields.emplace(str, 0);
			tmp->methods.emplace(str, mmx::contract::method_t());
			tmp->name = str;
			tmp->source = str;
			vnx::test::expect(tmp->num_bytes() > 7 * str.size(), true);
		}
		{
			auto tmp = mmx::contract::Binary::create();
			for(uint32_t i = 0; i < 1024; ++i) {
				tmp->line_info.emplace(i, i);
			}
			vnx::test::expect(tmp->num_bytes() > 8 * 1024, true);
		}
		{
			auto tmp = mmx::contract::TokenBase::create();
			tmp->meta_data = str;
			tmp->name = str;
			tmp->symbol = str;
			vnx::test::expect(tmp->num_bytes() > 3 * str.size(), true);
		}
		{
			auto tmp = mmx::contract::Executable::create();
			tmp->depends.emplace(str, mmx::addr_t());
			tmp->init_args.emplace_back(str);
			tmp->init_method = str;
			tmp->meta_data = str;
			tmp->name = str;
			tmp->symbol = str;
			vnx::test::expect(tmp->num_bytes() > 6 * str.size(), true);
		}
		{
			auto tmp = mmx::contract::MultiSig::create();
			for(uint32_t i = 0; i < 256; ++i) {
				tmp->owners.emplace(hash_t(std::to_string(i)));
			}
			vnx::test::expect(tmp->num_bytes() > 32 * 256, true);
		}
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("write_bytes()")
	{
		auto serialize = [](const auto& value, const int version) {
			std::vector<uint8_t> tmp;
			vnx::VectorOutputStream stream(&tmp);
			WriteBytes out(&stream, version);
			write_bytes(out, value);
			out.flush();
			return tmp;
		};
		{
			const bool value = true;
			const auto tmp = serialize(value, 0);
			vnx::test::expect(tmp.size(), 1u);
		}
		{
			const vnx::Variant value(true);
			const auto tmp = serialize(value, 0);
			vnx::test::expect(tmp.size(), 1u);
		}
		{
			const vnx::Variant value(1337);
			const auto tmp = serialize(value, 0);
			vnx::test::expect(tmp.size(), 8u);
		}
		{
			const vnx::Variant value(-1337);
			const auto tmp = serialize(value, 0);
			vnx::test::expect(tmp.size(), 8u);
		}
		{
			const std::vector<vnx::Variant> lhs = {vnx::Variant(true), vnx::Variant(uint64_t(0))};
			const std::vector<vnx::Variant> rhs = {vnx::Variant(uint64_t(1)), vnx::Variant(false)};
			vnx::test::expect(serialize(lhs, 0) == serialize(rhs, 0), true);
			vnx::test::expect(serialize(lhs, 1) != serialize(rhs, 1), true);
		}
		{
			const vnx::Variant lhs(int64_t(-1));
			const vnx::Variant rhs(std::numeric_limits<uint64_t>::max());
			vnx::test::expect(serialize(lhs, 0) == serialize(rhs, 0), true);
			vnx::test::expect(serialize(lhs, 1) != serialize(rhs, 1), true);
		}
		{
			const vnx::Variant value(1.5);
			vnx::test::expect(is_json(value), false);
			vnx::test::expect(serialize(value, 1).empty(), false);
		}
		{
			const vnx::Variant valid("test");
			const vnx::Variant invalid(std::vector<int8_t>{'t', 'e', 's', 't'});
			vnx::test::expect(is_json(valid), true);
			vnx::test::expect(is_json(invalid), false);
			vnx::test::expect(serialize(valid, 0) == serialize(invalid, 0), true);
			vnx::test::expect(serialize(valid, 1) != serialize(invalid, 1), true);
		}
		{
			const vnx::Variant valid(std::vector<vnx::Variant>{vnx::Variant(uint64_t(1))});
			const vnx::Variant invalid(std::vector<uint64_t>{1});
			vnx::test::expect(is_json(valid), true);
			vnx::test::expect(is_json(invalid), false);
			vnx::test::expect(serialize(valid, 0) == serialize(invalid, 0), true);
			vnx::test::expect(serialize(valid, 1) != serialize(invalid, 1), true);
		}
		{
			auto lhs = mmx::operation::Execute::create();
			auto rhs = mmx::operation::Execute::create();
			lhs->method = rhs->method = "test";
			lhs->args = {vnx::Variant(true), vnx::Variant(uint64_t(0))};
			rhs->args = {vnx::Variant(uint64_t(1)), vnx::Variant(false)};
			vnx::test::expect(lhs->calc_hash(false, 0) == rhs->calc_hash(false, 0), true);
			vnx::test::expect(lhs->calc_hash(false, 1) != rhs->calc_hash(false, 1), true);
		}
		{
			auto lhs = mmx::contract::Executable::create();
			auto rhs = mmx::contract::Executable::create();
			lhs->init_args = {vnx::Variant(true), vnx::Variant(uint64_t(0))};
			rhs->init_args = {vnx::Variant(uint64_t(1)), vnx::Variant(false)};
			vnx::test::expect(lhs->calc_hash(false, 0) == rhs->calc_hash(false, 0), true);
			vnx::test::expect(lhs->calc_hash(false, 1) != rhs->calc_hash(false, 1), true);
		}
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("transaction hash version")
	{
		auto params = mmx::ChainParams::create();
		params->hardfork2_height = 100;
		vnx::test::expect(get_transaction_version(params, 99), 0u);
		vnx::test::expect(get_transaction_version(params, 100), 1u);

		auto make_tx = [params](const uint32_t version, const std::vector<vnx::Variant>& args) {
			auto op = mmx::operation::Execute::create();
			op->method = "test";
			op->args = args;

			auto tx = mmx::Transaction::create();
			tx->version = version;
			tx->network = params->network;
			tx->nonce = 1;
			tx->execute.push_back(op);
			tx->static_cost = tx->calc_cost(params);
			tx->id = tx->calc_hash();
			tx->content_hash = tx->calc_hash(true);
			return tx;
		};

		const std::vector<vnx::Variant> lhs = {vnx::Variant(true), vnx::Variant(uint64_t(0))};
		const std::vector<vnx::Variant> rhs = {vnx::Variant(uint64_t(1)), vnx::Variant(false)};
		const auto lhs_v0 = make_tx(0, lhs);
		const auto rhs_v0 = make_tx(0, rhs);
		const auto lhs_v1 = make_tx(1, lhs);
		const auto rhs_v1 = make_tx(1, rhs);
		const std::vector<vnx::Variant> uint_args = {vnx::Variant(uint64_t(1) << 63)};
		const std::vector<vnx::Variant> int_args = {vnx::Variant(std::numeric_limits<int64_t>::min())};
		const auto uint_v0 = make_tx(0, uint_args);
		const auto int_v0 = make_tx(0, int_args);
		const auto uint_v1 = make_tx(1, uint_args);
		const auto int_v1 = make_tx(1, int_args);

		vnx::test::expect(lhs_v0->is_valid(params), true);
		vnx::test::expect(rhs_v0->is_valid(params), true);
		vnx::test::expect(lhs_v1->is_valid(params), true);
		vnx::test::expect(rhs_v1->is_valid(params), true);
		vnx::test::expect(lhs_v0->id == rhs_v0->id, true);
		vnx::test::expect(lhs_v1->id != rhs_v1->id, true);
		vnx::test::expect(uint_v0->id == int_v0->id, true);
		vnx::test::expect(uint_v1->id != int_v1->id, true);

		auto invalid_deploy = mmx::contract::Executable::create();
		vnx::test::expect(invalid_deploy->is_valid(), false);
		auto deploy_tx = mmx::Transaction::create();
		deploy_tx->version = 1;
		deploy_tx->network = params->network;
		deploy_tx->nonce = 1;
		deploy_tx->deploy = invalid_deploy;
		deploy_tx->static_cost = deploy_tx->calc_cost(params);
		deploy_tx->id = deploy_tx->calc_hash();
		deploy_tx->content_hash = deploy_tx->calc_hash(true);
		vnx::test::expect(deploy_tx->is_valid(params), true);

		auto make_solution_tx = [params](const uint32_t version) {
			auto first = mmx::solution::PubKey::create();
			auto second = mmx::solution::PubKey::create();
			second->pubkey = pubkey_t(skey_t(hash_t("second solution")));
			auto tx = mmx::Transaction::create();
			tx->version = version;
			tx->network = params->network;
			tx->nonce = 1;
			tx->sender = addr_t(hash_t("sender"));
			tx->solutions = {first, second};
			tx->static_cost = tx->calc_cost(params);
			tx->id = tx->calc_hash();
			tx->content_hash = tx->calc_hash(true);
			return tx;
		};
		const auto unused_v0 = make_solution_tx(0);
		const auto unused_v1 = make_solution_tx(1);
		vnx::test::expect(unused_v0->is_valid(params), true);
		vnx::test::expect(unused_v1->is_valid(params), false);

		auto used_v1 = make_solution_tx(1);
		auto signed_op = mmx::operation::Execute::create();
		signed_op->method = "test";
		signed_op->user = addr_t(hash_t("user"));
		signed_op->solution = 1;
		used_v1->execute.push_back(signed_op);
		used_v1->static_cost = used_v1->calc_cost(params);
		used_v1->id = used_v1->calc_hash();
		used_v1->content_hash = used_v1->calc_hash(true);
		vnx::test::expect(used_v1->is_valid(params), true);

		auto duplicate_v1 = make_solution_tx(1);
		duplicate_v1->solutions[1] = duplicate_v1->solutions[0];
		duplicate_v1->execute.push_back(signed_op);
		duplicate_v1->static_cost = duplicate_v1->calc_cost(params);
		duplicate_v1->id = duplicate_v1->calc_hash();
		duplicate_v1->content_hash = duplicate_v1->calc_hash(true);
		vnx::test::expect(duplicate_v1->is_valid(params), false);
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("MultiSig")
	{
		const hash_t txid;
		std::vector<std::pair<skey_t, pubkey_t>> keys;
		for(int i = 0; i < 10; ++i) {
			const auto skey = skey_t(hash_t(std::to_string(i)));
			keys.emplace_back(skey, pubkey_t(skey));
		}
		{
			auto tmp = mmx::contract::MultiSig::create();
			for(int i = 0; i < 3; ++i) {
				tmp->owners.insert(keys[i].second.get_addr());
			}
			tmp->num_required = 1;
			vnx::test::expect(tmp->is_valid(), true);

			for(int i = 0; i < 3; ++i) {
				auto sol = mmx::solution::PubKey::create();
				sol->pubkey = keys[i].second;
				sol->signature = signature_t::sign(keys[i].first, txid);
				tmp->validate(sol, txid);
			}
			{
				auto sol = mmx::solution::MultiSig::create();
				sol->num_required = tmp->num_required;
				for(int i = 0; i < 3; ++i) {
					auto tmp = mmx::solution::PubKey::create();
					tmp->pubkey = keys[i].second;
					tmp->signature = signature_t::sign(keys[i].first, txid);
					sol->solutions[tmp->pubkey.get_addr()] = tmp;
				}
				tmp->validate(sol, txid);
				tmp->validate(sol, txid, 1);
			}
			{
				auto sol = mmx::solution::PubKey::create();
				const auto skey = skey_t(hash_t::random());
				sol->pubkey = pubkey_t(skey);
				sol->signature = signature_t::sign(skey, txid);
				expect_throw([=]() {
					tmp->validate(sol, txid);
				});
			}
		}
		{
			auto tmp = mmx::contract::MultiSig::create();
			for(int i = 0; i < 5; ++i) {
				tmp->owners.insert(keys[i].second.get_addr());
			}
			tmp->num_required = 3;
			vnx::test::expect(tmp->is_valid(), true);
			{
				auto sol = mmx::solution::MultiSig::create();
				sol->num_required = tmp->num_required;
				for(int i = 0; i < 3; ++i) {
					auto tmp = mmx::solution::PubKey::create();
					tmp->pubkey = keys[i].second;
					tmp->signature = signature_t::sign(keys[i].first, txid);
					sol->solutions[tmp->pubkey.get_addr()] = tmp;
				}
				tmp->validate(sol, txid);
				tmp->validate(sol, txid, 1);
			}
			{
				auto sol = mmx::solution::MultiSig::create();
				for(int i = 2; i < 5; ++i) {
					auto tmp = mmx::solution::PubKey::create();
					tmp->pubkey = keys[i].second;
					tmp->signature = signature_t::sign(keys[i].first, txid);
					sol->solutions[tmp->pubkey.get_addr()] = tmp;
				}
				tmp->validate(sol, txid);
			}
			{
				auto sol = mmx::solution::MultiSig::create();
				sol->num_required = tmp->num_required;
				for(int i = 0; i < 3; ++i) {
					auto entry = mmx::solution::PubKey::create();
					entry->pubkey = keys[i].second;
					entry->signature = signature_t::sign(keys[i].first, txid);
					sol->solutions[entry->pubkey.get_addr()] = entry;
				}
				auto extra = mmx::solution::PubKey::create();
				extra->pubkey = keys[9].second;
				extra->signature = signature_t::sign(keys[9].first, txid);
				sol->solutions[extra->pubkey.get_addr()] = extra;
				tmp->validate(sol, txid);
				expect_throw([=]() {
					tmp->validate(sol, txid, 1);
				});
			}
			{
				auto sol = mmx::solution::MultiSig::create();
				sol->num_required = tmp->num_required - 1;
				for(int i = 0; i < 3; ++i) {
					auto entry = mmx::solution::PubKey::create();
					entry->pubkey = keys[i].second;
					entry->signature = signature_t::sign(keys[i].first, txid);
					sol->solutions[entry->pubkey.get_addr()] = entry;
				}
				tmp->validate(sol, txid);
				expect_throw([=]() {
					tmp->validate(sol, txid, 1);
				});
			}
			{
				auto sol = mmx::solution::MultiSig::create();
				sol->num_required = tmp->num_required;
				for(int i = 0; i < 3; ++i) {
					auto entry = mmx::solution::PubKey::create();
					entry->pubkey = keys[i].second;
					entry->signature = signature_t::sign(keys[i].first, txid);
					sol->solutions[entry->pubkey.get_addr()] = entry;
				}
				sol->solutions[keys[3].second.get_addr()] = mmx::solution::MultiSig::create();
				tmp->validate(sol, txid);
				expect_throw([=]() {
					tmp->validate(sol, txid, 1);
				});
			}
			{
				auto sol = mmx::solution::MultiSig::create();
				for(uint32_t i = 0; i < tmp->num_required; ++i) {
					auto tmp = mmx::solution::PubKey::create();
					const auto skey = skey_t(hash_t::random());
					tmp->pubkey = skey;
					tmp->signature = signature_t::sign(skey, txid);
					sol->solutions[tmp->pubkey.get_addr()] = tmp;
				}
				expect_throw([=]() {
					tmp->validate(sol, txid);
				});
			}
		}
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("implicit deployment output ordering")
	{
		std::unordered_map<addr_t, uint128> amounts;
		amounts[addr_t(hash_t("currency_c"))] = 33;
		amounts[addr_t(hash_t("currency_a"))] = 11;
		amounts[addr_t(hash_t("currency_zero"))] = 0;
		amounts[addr_t(hash_t("currency_b"))] = 22;
		const addr_t deploy_address(hash_t("deploy"));

		std::vector<txout_t> legacy;
		handle_implicit_deposit(legacy, amounts, deploy_address, true, false);
		size_t index = 0;
		for(const auto& entry : amounts) {
			if(entry.second) {
				vnx::test::expect(legacy[index].contract, entry.first);
				vnx::test::expect(legacy[index].amount, entry.second);
				index++;
			}
		}
		vnx::test::expect(index, legacy.size());

		std::vector<txout_t> ordered;
		handle_implicit_deposit(ordered, amounts, deploy_address, true, true);
		vnx::test::expect(ordered.size(), size_t(3));
		for(size_t i = 0; i < ordered.size(); ++i) {
			vnx::test::expect(ordered[i].address, deploy_address);
			vnx::test::expect(ordered[i].amount, amounts.at(ordered[i].contract));
			if(i) {
				vnx::test::expect(ordered[i - 1].contract < ordered[i].contract, true);
			}
		}

		expect_throw([&]() {
			std::vector<txout_t> outputs;
			handle_implicit_deposit(outputs, amounts, deploy_address, false, true);
		});
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("space difficulty adjustment")
	{
		auto params = ChainParams::create();
		params->challenge_interval = 256;
		params->avg_proof_count = 4;

		auto prev = BlockHeader::create();
		prev->space_diff = 1000;
		prev->space_fork_len = 256;

		prev->space_fork_proofs = 512;
		vnx::test::expect(calc_new_space_diff(params, prev), uint64_t(969));

		prev->space_fork_proofs = 1024;
		vnx::test::expect(calc_new_space_diff(params, prev), uint64_t(999));

		prev->space_fork_proofs = 1025;
		vnx::test::expect(calc_new_space_diff(params, prev), uint64_t(1001));

		prev->space_fork_proofs = 1536;
		vnx::test::expect(calc_new_space_diff(params, prev), uint64_t(1031));
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("proof_verify")
	{
		mmx::hash_t plot_id;
		mmx::hash_t challenge;
		std::vector<uint32_t> x_values;
		vnx::from_string("156EBEA58EF0E25E9647C87380238F45E4E446114ED78F6B40C626319EE7DD21", challenge);
		vnx::from_string("60C67427E27FBD77C8BDFF5EB1CC3696C08926FA12BCE8B1AE48E87099F9366B", plot_id);
		vnx::from_string("[3684070240, 4088919472, 4255854024, 2557705011, 2826775019, 784116104, 3002057429, 1544955509, 1600690361, 1551417277, 2728397286, 1771107893, 1187799433, 1044600637, 1880286022, 1921473397, 4059605908, 3921758377, 1663788388, 2187951111, 1469314847, 2221602546, 3049849478, 2483049477, 783906790, 1769349661, 627534699, 1664365119, 3108470239, 4050165503, 1719994423, 2296755013, 3689388662, 173076783, 178304083, 3395522713, 1454472817, 3194528037, 1512291786, 1987638418, 1143780087, 3120478614, 2855051906, 693584283, 3818941816, 4127002689, 2989697755, 3891407791, 2509655266, 4258376726, 1843252036, 3191219821, 2088352375, 213252018, 4115819364, 3175076101, 3561808706, 1948511669, 3322128563, 3750559212, 2272209440, 1293941526, 437177217, 2820197201, 3807400022, 7496129, 2683510002, 3807839482, 2233243744, 2411092355, 1331204979, 2038088672, 2167782813, 3830146105, 537456114, 2401528407, 2652250456, 2221908904, 890566783, 708924513, 2596290458, 340917615, 3250050811, 3771386335, 3494357838, 1179822413, 2341748577, 602106011, 1122065619, 252962133, 278550961, 1768804869, 669497081, 1990086308, 2491380917, 51625349, 4207300886, 3095591768, 1852131389, 609642249, 2918683512, 2059312217, 3335572914, 2736167997, 1528047374, 4124848408, 902683345, 4263117025, 108772979, 485864815, 2410357795, 908723453, 1183430568, 2815414658, 2737238764, 2669408162, 2850938826, 2890536155, 491707862, 2553723643, 1034532861, 3214153497, 3097594346, 2701020101, 678153046, 2932267943, 1365864923, 532310940, 2351720145, 4080824906, 2893128375, 2595930727, 1064911548, 3834810248, 3565525092, 163085774, 685730942, 2810511962, 2540444228, 1857924416, 4174369771, 2145288036, 587439552, 718732787, 1169724691, 3254817017, 3946843084, 954721517, 3373230078, 3637676521, 1331632982, 4086478124, 4116294100, 4120279824, 476981752, 2430423022, 220679215, 4117454286, 4166904409, 2171504903, 2001727739, 3383221100, 2596677253, 988991329, 2638232513, 1095569023, 3303068778, 1931231583, 2226576220, 1480273400, 3911488963, 1608929138, 1376754282, 61629307, 3957255986, 514129543, 2169952004, 3308565016, 3572656193, 1573653323, 961047589, 2310528924, 2099635716, 817068327, 3653864895, 4168803514, 2147588334, 2794673138, 492271828, 3268899536, 1623851505, 1985375222, 396546240, 3609981176, 2079278511, 2161006185, 2007577134, 2954139926, 1277553298, 3205868414, 4257573912, 3376256719, 4227206123, 585150605, 2904436845, 2619013042, 3125718317, 3035845111, 2049651560, 161957643, 393761167, 2783560380, 1211203226, 3313590097, 479870197, 830535414, 3613172362, 3953259697, 265953611, 1493207470, 955279780, 2133758876, 2884678190, 3234737433, 1365475005, 2908229202, 2072744826, 4263640821, 2236131683, 894009793, 307201858, 3291293763, 2184230914, 776021200, 867100221, 4032840254, 2454442006, 1289389606, 1247346023, 386849697, 1757849095, 973341783, 3958516371, 1277136670, 205471439, 2514111789, 1777386820, 1436581469, 1494466641, 512070215, 2845825157, 329403080, 1115243938, 4009264613, 3806285763, 3170487941]", x_values);

		const auto plot_challenge = get_plot_challenge(challenge, plot_id);
		mmx::pos::verify(x_values, plot_challenge, plot_id, 4, 0, 32, false);
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("proof_order")
	{
		mmx::ProofOfSpaceOG proof;
		vnx::from_string("{\
			\"plot_id\": \"8FA05447F4F0849B7875E0D0D25B99360F8A7981C67DE7CA5FCF1E1483089F82\",\
			\"challenge\": \"3BD3D3158D26678DBD4910F4F8975F5177C4C45A5B68D52686939566C5D88239\",\
			\"farmer_key\": \"027D7562FB5A8967E57A22F876302F75BA3AE3980607FB32E4439681F820AE398F\",\
			\"ksize\": 29,\
			\"seed\": \"B655BE5A884F7CC18FB3D423F6E9D48B229DD13DD1CC3B9D7A165012077D49D3\",\
			\"proof_xs\": [41526030, 190034280, 27487774, 360531876, 157328122, 533344899, 348912715, 158286857, 500512399, 286789283, 309409411, 33301427, 291496595, 292537, 431952279, 209584997, 111041179, 225686812, 377306265, 45918619, 136492725, 443847657, 63762825, 455772217, 299457809, 62819158, 423066079, 70184667, 116121877, 262069313, 94597380, 277096972, 178726801, 264024912, 497654815, 81149636, 201256170, 209529847, 86228594, 32668245, 122504482, 174029193, 404468875, 222875439, 241585134, 438378901, 310806690, 77808852, 506242593, 337807442, 171130081, 360833911, 483590771, 498133539, 78329797, 41557646, 163327753, 315798381, 131747531, 361264561, 216455451, 179665178, 51870911, 429035183, 295349671, 152798101, 253786116, 433103191, 476044027, 346642880, 47227825, 208846273, 206436033, 245874067, 427075796, 180779200, 410970246, 1143092, 50889398, 224426279, 375125060, 188487454, 319636984, 272259131, 377087291, 271901983, 531636482, 454874007, 274228377, 431843070, 523612467, 361408983, 423618927, 339345523, 86142409, 160801159, 22024508, 233678781, 241239177, 475088783, 400172747, 362038581, 429952975, 121634389, 179032692, 152394426, 223298082, 93030597, 63400229, 175256560, 530644023, 21993664, 153789041, 515107385, 135370091, 156498932, 72211704, 400919262, 136383461, 504380151, 239462247, 184409768, 245564618, 264419588, 183760152, 303573155, 280701899, 412267540, 281366400, 318612884, 281199257, 28786199, 280595286, 469254350, 516006656, 76648711, 534052766, 109825608, 383408610, 400602196, 201747007, 232103494, 225366639, 473932026, 373853689, 523521134, 385137715, 297896772, 460856009, 253065215, 191027004, 302714203, 102745112, 118857551, 531336719, 298547044, 308312588, 441150850, 177353289, 366287353, 117270343, 323760640, 436125237, 193628024, 496102441, 192425221, 174984738, 267393617, 119828474, 382207855, 157357834, 102830320, 69524625, 32453159, 470198640, 253550250, 12023423, 143563219, 38100930, 259685561, 358040000, 277554148, 502359901, 375665759, 268245745, 193785837, 21177576, 97132723, 237830009, 390049154, 424082856, 287383135, 482999386, 93334862, 211737164, 32954960, 379554381, 329067393, 322071582, 452967760, 223523925, 394112637, 91770475, 33515598, 41541163, 159354561, 448723432, 360714676, 298810627, 463092740, 8253330, 416722492, 172191294, 358486549, 286025427, 260690064, 290924466, 157109118, 14568701, 256902937, 225155064, 507728616, 21730277, 31804253, 365161673, 184388967, 36778686, 241694509, 71357500, 429209559, 275960351, 244822214, 345055770, 122399096, 93423247, 5590085, 299893246, 386457316, 300993063, 533350058, 313848074, 106703937, 516682805, 49602142, 321158224, 265493627, 329208949, 45211675, 112966538, 523299896, 80915641, 499055347, 124794444, 78543398, 155955534, 393135459]\
		}", proof);

		const auto plot_filter = 4;
		const auto plot_challenge = get_plot_challenge(proof.challenge, proof.plot_id);

		mmx::pos::verify(proof.proof_xs, plot_challenge, proof.plot_id, plot_filter, 0, proof.ksize, false);

		std::default_random_engine engine;
		for(int i = 0; i < 100; ++i) {
			std::shuffle(proof.proof_xs.begin(), proof.proof_xs.end(), engine);
			expect_throw([=]() {
				mmx::pos::verify(proof.proof_xs, plot_challenge, proof.plot_id, plot_filter, 0, proof.ksize, false);
			});
		}
	}
	VNX_TEST_END()

	VNX_TEST_BEGIN("mnemonic")
	{
		vnx::test::expect(
				mmx::mnemonic::words_to_string(mmx::mnemonic::seed_to_words(hash_t(), mmx::mnemonic::wordlist_en)),
				"abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon art");
		vnx::test::expect(
				mmx::mnemonic::words_to_seed(mmx::mnemonic::string_to_words("void come effort suffer camp survey warrior heavy shoot primary clutch crush open amazing screen patrol group space point ten exist slush involve unfold"), mmx::mnemonic::wordlist_en).to_string(),
				"8F9D98FD746F9D0AFA660965B00FB2891AB25495C653D37DB50D52EC1AC185F5");
		hash_t seed;
		vnx::from_string("8F9D98FD746F9D0AFA660965B00FB2891AB25495C653D37DB50D52EC1AC185F5", seed);
		vnx::test::expect(seed.to_string(), "8F9D98FD746F9D0AFA660965B00FB2891AB25495C653D37DB50D52EC1AC185F5");
		vnx::test::expect(
				mmx::mnemonic::words_to_string(mmx::mnemonic::seed_to_words(seed, mmx::mnemonic::wordlist_en)),
				"void come effort suffer camp survey warrior heavy shoot primary clutch crush open amazing screen patrol group space point ten exist slush involve unfold");
	}
	VNX_TEST_END()

	mmx::secp256k1_free();

	return vnx::test::done();
}
