#include <iostream>
#include <string>
#include <cstdlib>
#include <ctime>

using namespace std;

// Transaction details — who's sending, who's receiving, how much
struct TransactionRequest {
    string payer;
    string payee;
    double amount;
    string currency;

    TransactionRequest(const string& payer, const string& payee, double amount, const string& currency) {
        this->payer = payer;
        this->payee = payee;
        this->amount = amount;
        this->currency = currency;
    }
};


// ----------------------------
// Bank interface — each provider plugs in their own bank logic
// ----------------------------
class BankConnector {
public:
    virtual bool transferFunds(double amount) = 0;
    virtual ~BankConnector() {}
};

class PhonePeBankConnector : public BankConnector {
public:
    bool transferFunds(double amount) override {
        // ~80% chance of success (simulated)
        return (rand() % 100) < 80;
    }
};

class StripeBankConnector : public BankConnector {
public:
    bool transferFunds(double amount) override {
        cout << "[Bank-Stripe] Attempting transfer of " << amount << "...\n";
        // ~90% chance of success (simulated)
        return (rand() % 100) < 90;
    }
};

// ----------------------------
// Base gateway — defines the flow, subclasses fill in the steps
// ----------------------------
class TransactionGateway {
protected:
    BankConnector* bank;
public:
    TransactionGateway() : bank(nullptr) {}
    virtual ~TransactionGateway() { delete bank; }

    // standard flow: validate → initiate → confirm
    virtual bool processPayment(TransactionRequest* req) {
        if (!validatePayment(req)) {
            cout << "[Gateway] Validation failed for " << req->payer << ".\n";
            return false;
        }
        if (!initiatePayment(req)) {
            cout << "[Gateway] Could not initiate payment for " << req->payer << ".\n";
            return false;
        }
        if (!confirmPayment(req)) {
            cout << "[Gateway] Confirmation step failed for " << req->payer << ".\n";
            return false;
        }
        return true;
    }

    virtual bool validatePayment(TransactionRequest* req) = 0;
    virtual bool initiatePayment(TransactionRequest* req) = 0;
    virtual bool confirmPayment(TransactionRequest* req) = 0;
};

// ----------------------------
// PhonePe implementation
// ----------------------------
class PhonePeGateway : public TransactionGateway {
public:
    PhonePeGateway() {
        bank = new PhonePeBankConnector();
    }

    bool validatePayment(TransactionRequest* req) override {
        cout << "[PhonePe] Checking transaction details for " << req->payer << ".\n";
        return req->amount > 0 && req->currency == "INR";
    }

    bool initiatePayment(TransactionRequest* req) override {
        cout << "[PhonePe] Sending " << req->amount << " " << req->currency
             << " from " << req->payer << " to " << req->payee << ".\n";
        return bank->transferFunds(req->amount);
    }

    bool confirmPayment(TransactionRequest* req) override {
        cout << "[PhonePe] Payment confirmed for " << req->payer << ".\n";
        return true;
    }
};

// ----------------------------
// Stripe implementation
// ----------------------------
class StripeGateway : public TransactionGateway {
public:
    StripeGateway() {
        bank = new StripeBankConnector();
    }

    bool validatePayment(TransactionRequest* req) override {
        cout << "[Stripe] Validating request from " << req->payer << ".\n";
        return req->amount > 0;
    }

    bool initiatePayment(TransactionRequest* req) override {
        cout << "[Stripe] Processing " << req->amount << " " << req->currency
             << " for " << req->payer << ".\n";
        return bank->transferFunds(req->amount);
    }

    bool confirmPayment(TransactionRequest* req) override {
        cout << "[Stripe] Transaction finalized for " << req->payer << ".\n";
        return true;
    }
};

// ----------------------------
// Proxy — wraps a gateway and retries on failure
// ----------------------------
class GatewayProxy : public TransactionGateway {
    TransactionGateway* realGateway;
    int maxRetries;
public:
    GatewayProxy(TransactionGateway* gateway, int maxRetries) {
        this->realGateway = gateway;
        this->maxRetries = maxRetries;
    }
    ~GatewayProxy() { delete realGateway; }

    bool processPayment(TransactionRequest* req) override {
        bool success = false;
        for (int attempt = 0; attempt < maxRetries; ++attempt) {
            if (attempt > 0) {
                cout << "[Proxy] Retry attempt " << (attempt + 1)
                     << " for " << req->payer << ".\n";
            }
            success = realGateway->processPayment(req);
            if (success) break;
        }
        if (!success) {
            cout << "[Proxy] All " << maxRetries
                 << " attempts failed for " << req->payer << ".\n";
        }
        return success;
    }

    bool validatePayment(TransactionRequest* req) override { return realGateway->validatePayment(req); }
    bool initiatePayment(TransactionRequest* req) override { return realGateway->initiatePayment(req); }
    bool confirmPayment(TransactionRequest* req) override  { return realGateway->confirmPayment(req); }
};

// ----------------------------
// Provider type enum
// ----------------------------
enum class ProviderType {
    PHONEPE,
    STRIPE
};

// ----------------------------
// Factory — hands out the right gateway (Singleton)
// ----------------------------
class ProviderFactory {
private:
    static ProviderFactory instance;
    ProviderFactory() {}
    ProviderFactory(const ProviderFactory&) = delete;
    ProviderFactory& operator=(const ProviderFactory&) = delete;

public:
    static ProviderFactory& getInstance() { return instance; }

    TransactionGateway* getGateway(ProviderType type) {
        if (type == ProviderType::PHONEPE) {
            return new GatewayProxy(new PhonePeGateway(), 3);
        } else {
            return new GatewayProxy(new StripeGateway(), 1);
        }
    }
};

ProviderFactory ProviderFactory::instance;

// ----------------------------
// TransactionService — single point for triggering payments (Singleton)
// ----------------------------
class TransactionService {
private:
    static TransactionService instance;
    TransactionGateway* activeGateway;

    TransactionService() : activeGateway(nullptr) {}
    ~TransactionService() { delete activeGateway; }
    TransactionService(const TransactionService&) = delete;
    TransactionService& operator=(const TransactionService&) = delete;

public:
    static TransactionService& getInstance() { return instance; }

    void setGateway(TransactionGateway* gw) {
        if (activeGateway) delete activeGateway;
        activeGateway = gw;
    }

    bool processPayment(TransactionRequest* req) {
        if (!activeGateway) {
            cout << "[TransactionService] No gateway configured.\n";
            return false;
        }
        return activeGateway->processPayment(req);
    }
};

TransactionService TransactionService::instance;

// ----------------------------
// Controller — entry point for all client requests (Singleton)
// ----------------------------
class PaymentController {
private:
    static PaymentController instance;
    PaymentController() {}
    PaymentController(const PaymentController&) = delete;
    PaymentController& operator=(const PaymentController&) = delete;

public:
    static PaymentController& getInstance() { return instance; }

    bool handlePayment(ProviderType type, TransactionRequest* req) {
        TransactionGateway* gw = ProviderFactory::getInstance().getGateway(type);
        TransactionService::getInstance().setGateway(gw);
        return TransactionService::getInstance().processPayment(req);
    }
};

PaymentController PaymentController::instance;

int main() {
    srand(static_cast<unsigned>(time(nullptr)));

    TransactionRequest* req1 = new TransactionRequest("Rahul", "Priya", 1500.0, "INR");

    cout << "Processing via PhonePe\n";
    cout << "------------------------------\n";
    bool result1 = PaymentController::getInstance().handlePayment(ProviderType::PHONEPE, req1);
    cout << "Result: " << (result1 ? "SUCCESS" : "FAIL") << "\n";
    cout << "------------------------------\n\n";

    TransactionRequest* req2 = new TransactionRequest("Priya", "Rahul", 200.0, "USD");

    cout << "Processing via Stripe\n";
    cout << "------------------------------\n";
    bool result2 = PaymentController::getInstance().handlePayment(ProviderType::STRIPE, req2);
    cout << "Result: " << (result2 ? "SUCCESS" : "FAIL") << "\n";
    cout << "------------------------------\n";

    return 0;
}
