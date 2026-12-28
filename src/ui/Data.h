// Data.h: the values of a mod as RmlUi's variables.

#pragma once

#include "ui/Page.h"

#include <RmlUi/Core/DataVariable.h>
#include <RmlUi/Core/Types.h>

namespace patella::ui {

inline constexpr int MaxRows = 1000; // of a list that is shown

// One field of a TPageData and everything in it. A page has one for each field.
class TFieldVariable {
public:
	explicit TFieldVariable(TPageData::TField &Its) : Field(Its), Scalar(*this, Rml::DataVariableType::Scalar), List(*this, Rml::DataVariableType::Array), Table(*this, Rml::DataVariableType::Struct) {}
	TFieldVariable(const TFieldVariable &) = delete;
	TFieldVariable &operator=(const TFieldVariable &) = delete;

	[[nodiscard]] Rml::DataVariable Root() { return Variable(Field.Value); }
	[[nodiscard]] bool IsNew() const { return Field.Version != Seen; }
	// Whether it has changed since the last question.
	bool HasNews();

private:
	class TDefinition final : public Rml::VariableDefinition {
	public:
		TDefinition(TFieldVariable &Its, Rml::DataVariableType Type) : VariableDefinition(Type), Owner(Its) {}
		bool Get(void *Value, Rml::Variant &Out) override;
		bool Set(void *Value, const Rml::Variant &In) override;
		int Size(void *Value) override;
		Rml::DataVariable Child(void *Value, const Rml::DataAddressEntry &Address) override;

	private:
		TFieldVariable &Owner;
	};
	[[nodiscard]] Rml::DataVariable Variable(TValue &Value);

	TPageData::TField &Field;
	TDefinition Scalar, List, Table;
	TValue Nothing; // stands for a name that a row doesn't have
	std::uint64_t Seen = 0;
};

[[nodiscard]] TValue FromVariant(const Rml::Variant &Value);

} // namespace patella::ui
