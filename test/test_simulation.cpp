#include <mmx/Node.h>
#include <mmx/contract/Executable.hxx>
#include <mmx/operation/Deposit.hxx>
#include <mmx/solution/PubKey.hxx>
#include <mmx/vm/Compiler.h>
#include <vnx/vnx.h>
#include <filesystem>

namespace mmx {

class SimulationFixture : public Node {
public:
	SimulationFixture(const std::string& path) : Node("SimulationFixture") {
		db = std::make_shared<DataBase>(2);
		if(!db) {
			throw std::logic_error("missing test database");
		}
		db->open_async(tx_index, path + "tx_index");
		db->open_async(balance_table, path + "balances");
		db->open_async(contract_map, path + "contracts");
		db->open_async(contract_depends, path + "dependencies");
		db->sync();
		storage = std::make_shared<vm::StorageDB>(path, db);
		if(!storage) {
			throw std::logic_error("missing test storage");
		}
		storage->read_balance = [](const addr_t&, const addr_t&) { return std::make_unique<uint128>(0); };
	}

	uint32_t get_height() const override {
		if(!params) {
			throw std::logic_error("missing chain parameters");
		}
		return std::max(params->hardfork2_height, params->transaction_activation);
	}

	void check() {
		const skey_t key(hash_t("simulation test"));
		const pubkey_t pubkey(key);
		const auto owner = pubkey.get_addr();
		const addr_t token(hash_t("test token"));
		auto contract = contract::Executable::create();
		auto tx = Transaction::create();
		auto op = operation::Deposit::create();
		if(!params || !contract || !tx || !op) {
			throw std::logic_error("missing simulation fixture data");
		}
		contract->binary = hash_t("test binary");
		contract_map.insert(contract->binary, vm::compile(
			"function buy() public payable { mint(this.user, this.deposit.amount * 2); }"));
		contract_map.insert(token, contract);
		balance_table.insert({owner, addr_t()}, 10000000);

		const auto rejects = [](auto call) {
			try { call(); } catch(const std::exception&) { return; }
			throw std::logic_error("unexpected acceptance");
		};
		rejects([&]() { simulate(nullptr); });
		rejects([&]() { validate(std::shared_ptr<const Transaction>{}); });
		tx->version = 1;
		tx->network = params->network;
		rejects([&]() { simulate(tx); });
		tx->sender = owner;
		tx->max_fee_amount = 1000000;
		tx->add_input(addr_t(), owner, 100000);
		tx->inputs.at(0).solution = 0;
		op->user = owner;
		op->address = token;
		op->method = "buy";
		op->amount = 100000;
		op->solution = 0;
		tx->execute.push_back(op);
		tx->finalize();
		tx->reset(params);

		const auto preview = simulate(tx);
		if(preview.did_fail || preview.outputs.empty() || preview.outputs[0].contract != token
			|| preview.outputs[0].address != owner || preview.outputs[0].amount != 200000
			|| preview.total_fee <= tx->static_cost + params->min_txfee_sign) {
			throw std::logic_error("unexpected simulation: " + vnx::to_string(preview));
		}
		tx->update(preview, params);
		rejects([&]() { simulate(tx); });
		tx->reset(params);
		rejects([&]() { validate(tx); });
		const auto solution = solution::PubKey::create();
		if(!solution) {
			throw std::logic_error("missing test solution");
		}
		solution->pubkey = pubkey;
		solution->signature = signature_t::sign(key, tx->id);
		tx->solutions.push_back(solution);
		tx->reset(params);
		rejects([&]() { simulate(tx); });
		const auto verified = validate(tx);
		uint128 balance;
		if(preview.calc_hash() != verified.calc_hash() || tx_index.count(tx->id) || !tx_pool.empty()
			|| !balance_table.find({owner, addr_t()}, balance) || balance != 10000000) {
			throw std::logic_error("simulation changed state or disagreed with signed validation");
		}
	}
};

} // mmx

int main(int argc, char** argv) {
	vnx::init("test_simulation", argc, argv);
	mmx::secp256k1_init();
	const auto path = std::filesystem::temp_directory_path() / ("mmx-simulation-" + std::to_string(vnx::rand64()));
	if(!std::filesystem::create_directory(path)) {
		throw std::logic_error("cannot create simulation directory");
	}
	mmx::SimulationFixture(path.string() + "/").check();
	std::filesystem::remove_all(path);
	mmx::secp256k1_free();
	vnx::close();
}
