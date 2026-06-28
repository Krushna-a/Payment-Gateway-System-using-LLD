# Payment Gateway System — Low Level Design (C++)

> A production-inspired LLD implementation of a multi-provider payment processing system, built in C++ using real-world design patterns and OOP principles.

---

## Problem Statement

Design a flexible and extensible payment gateway system that can:

- Support multiple payment providers (PhonePe, Stripe, etc.)
- Process transactions through a standard validate → initiate → confirm pipeline
- Automatically retry failed transactions based on provider configuration
- Allow switching providers at runtime without changing client code
- Keep all components loosely coupled and independently replaceable

---

## Functional Requirements

- Accept a transaction request containing payer, payee, amount, and currency
- Route the request to the appropriate payment provider (PhonePe / Stripe)
- Each provider validates, initiates, and confirms the payment in sequence
- If a payment fails, the system retries up to a configured number of times
- Return a final SUCCESS or FAIL result to the caller

---

## Non-Functional Requirements

- **Extensibility** — adding a new provider should require zero changes to existing classes
- **Resilience** — transient failures are handled transparently via retry logic
- **Single Responsibility** — each class owns exactly one concern
- **Testability** — all dependencies are abstracted behind interfaces, easy to mock
- **No Global State** — controlled via Singleton instances with private constructors

---

## Happy Flow

```ini
Client (main)
    │
    ▼
PaymentController.handlePayment(ProviderType, TransactionRequest)
    │
    ▼
ProviderFactory.getGateway(ProviderType)
    │  returns GatewayProxy wrapping concrete gateway
    ▼
TransactionService.setGateway(gateway)
TransactionService.processPayment(request)
    │
    ▼
GatewayProxy.processPayment(request)   ← retries on failure
    │
    ▼
ConcreteGateway (PhonePeGateway / StripeGateway)
    ├── validatePayment(request)   ← amount, currency checks
    ├── initiatePayment(request)   ← calls BankConnector.transferFunds()
    └── confirmPayment(request)    ← finalizes transaction

```

## UML Diagram
<img width="1201" height="871" alt="payment_gateway_uml_diagram" src="https://github.com/user-attachments/assets/81897a37-3f85-4954-849d-6985df616aac" />
---

## Component Breakdown

| Component | Role |
|---|---|
| `TransactionRequest` | Data object holding payer, payee, amount, currency |
| `BankConnector` | Abstract interface for actual fund transfer |
| `PhonePeBankConnector` | PhonePe's bank simulation (~80% success) |
| `StripeBankConnector` | Stripe's bank simulation (~90% success) |
| `TransactionGateway` | Abstract base defining the 3-step payment template |
| `PhonePeGateway` | Concrete gateway for PhonePe (INR only) |
| `StripeGateway` | Concrete gateway for Stripe (any currency) |
| `GatewayProxy` | Wraps any gateway, adds configurable retry logic |
| `ProviderType` | Enum identifying available providers |
| `ProviderFactory` | Creates and returns the correct wrapped gateway |
| `TransactionService` | Holds the active gateway, single entry point for payments |
| `PaymentController` | Top-level controller; orchestrates factory + service |

---

## Design Patterns Used

### 1. Template Method Pattern

**Where:** `TransactionGateway::processPayment()`

The base class defines the payment algorithm skeleton — validate, initiate, confirm — in a fixed order. Concrete subclasses (`PhonePeGateway`, `StripeGateway`) only override the individual steps, not the overall flow. This ensures the pipeline never breaks regardless of which provider is used.

```cpp
// Base class controls the flow
bool processPayment(TransactionRequest* req) {
    if (!validatePayment(req)) ...
    if (!initiatePayment(req)) ...
    if (!confirmPayment(req)) ...
}

// Subclass fills in the steps
bool validatePayment(TransactionRequest* req) override { ... }

```

---

### 2. Strategy Pattern

**Where:** `BankConnector` interface + `PhonePeBankConnector` / `StripeBankConnector`

The actual fund transfer logic is abstracted behind `BankConnector`. Each gateway holds a pointer to its own bank implementation. Swapping the bank logic doesn't touch the gateway code at all — it's pure strategy injection.

```cpp
class BankConnector {
public:
    virtual bool transferFunds(double amount) = 0;
};

```

---

### 3. Proxy Pattern

**Where:** `GatewayProxy`

`GatewayProxy` wraps any `TransactionGateway` and transparently adds retry logic. The client never knows a proxy is involved — it just calls `processPayment()`. This keeps resilience concerns completely separate from business logic.

```cpp
// PhonePe gets 3 retries, Stripe gets 1
return new GatewayProxy(new PhonePeGateway(), 3);
return new GatewayProxy(new StripeGateway(), 1);

```

---

### 4. Factory Pattern

**Where:** `ProviderFactory::getGateway(ProviderType)`

Object creation is centralized. The client passes an enum value and gets back a fully configured, proxy-wrapped gateway. Adding a new provider means adding one `if` branch here — nothing else changes.

---

### 5. Singleton Pattern

**Where:** `ProviderFactory`, `TransactionService`, `PaymentController`

All three coordination classes are Singletons. They have no meaningful per-instance state and should have exactly one instance throughout the program lifetime. Copy constructors and assignment operators are explicitly deleted to prevent accidental duplication.

```cpp
ProviderFactory(const ProviderFactory&) = delete;
ProviderFactory& operator=(const ProviderFactory&) = delete;

```

---

## SOLID Principles

### S — Single Responsibility Principle

Every class has one reason to change:

- `TransactionRequest` only holds data
- `BankConnector` only handles fund transfer
- `GatewayProxy` only handles retries
- `ProviderFactory` only handles object creation
- `PaymentController` only handles request routing

### O — Open/Closed Principle

The system is open for extension, closed for modification. Adding a new provider (say, PayPal) requires:

- A new `PayPalBankConnector : BankConnector`
- A new `PayPalGateway : TransactionGateway`
- One new case in `ProviderFactory`

Zero existing classes are touched.

### L — Liskov Substitution Principle

`GatewayProxy` extends `TransactionGateway` and can fully substitute it anywhere. The client code in `TransactionService` holds a `TransactionGateway*` pointer and works identically whether it points to a raw gateway or a proxy-wrapped one.

### I — Interface Segregation Principle

`BankConnector` exposes only `transferFunds()`. Gateways don't care about how the bank is implemented internally — they only need to call one method. No fat interfaces forcing unused method implementations.

### D — Dependency Inversion Principle

High-level modules depend on abstractions, not concretions:

- `TransactionGateway` depends on `BankConnector` (abstract), not `PhonePeBankConnector` (concrete)
- `TransactionService` depends on `TransactionGateway` (abstract), not any specific gateway
- `PaymentController` depends on `ProviderFactory` and `TransactionService`, both accessed via stable interfaces

---

## DRY — Don't Repeat Yourself

- The 3-step payment pipeline (validate → initiate → confirm) is written once in `TransactionGateway::processPayment()` and reused by all providers. Without Template Method, every gateway would duplicate this flow.
- Retry logic lives exclusively in `GatewayProxy`. No gateway class handles retries on its own.
- Singleton boilerplate (private constructor, deleted copy, static instance) follows a consistent pattern across all three Singleton classes.

---

## Principle of Least Knowledge (Law of Demeter)

Each class talks only to its immediate collaborators:

- `PaymentController` only talks to `ProviderFactory` and `TransactionService` — it has no idea what `PhonePeGateway` or `BankConnector` look like
- `TransactionService` only talks to `TransactionGateway` — it never reaches into the gateway's internal bank connector
- `PhonePeGateway` only talks to `BankConnector` — it doesn't know or care about proxy wrapping or retry counts

No class reaches through another object to access a third one's internals.

---

## Tradeoffs & Design Decisions

| Decision | Benefit | Tradeoff |
|---|---|---|
| Singleton for Factory/Service/Controller | Avoids redundant instances, globally accessible | Harder to unit test in isolation; not thread-safe without mutex |
| Raw pointers instead of `shared_ptr` | Simpler, no overhead, matches interview-style C++ | Manual memory management, potential leaks if not deleted properly |
| Retry count configured per provider in Factory | Per-provider flexibility without client code changes | Retry config is hardcoded in Factory, not externally configurable |
| Template Method over pure delegation | Enforces consistent pipeline ordering | Subclasses must implement all 3 steps even if one is trivial |
| Enum-based provider selection | Simple, readable, type-safe | Adding a provider requires touching the enum and Factory |
| Simulated bank success rates | Demonstrates real-world failure handling | Not deterministic; output varies per run |

---

## How to Run

```bash
g++ -o payment PaymentGatewayApplication.cpp
./payment

```

Expected output:

```md
Processing via PhonePe
------------------------------
[PhonePe] Checking transaction details for Rahul.
[PhonePe] Sending 1500 INR from Rahul to Priya.
Result: SUCCESS
------------------------------

Processing via Stripe
------------------------------
[Stripe] Validating request from Priya.
[Stripe] Processing 200 USD for Priya.
Result: SUCCESS
------------------------------

```

---

## Key Takeaways

This project demonstrates how classic LLD patterns work together in a real use case:

- **Template Method** enforces a consistent processing pipeline
- **Strategy** keeps bank logic swappable without touching gateways
- **Proxy** adds cross-cutting concerns (retries) transparently
- **Factory** centralizes object creation and provider configuration
- **Singleton** ensures shared services have one controlled instance

Every design decision here maps directly to a SOLID principle — the system is built to be extended, not modified.
