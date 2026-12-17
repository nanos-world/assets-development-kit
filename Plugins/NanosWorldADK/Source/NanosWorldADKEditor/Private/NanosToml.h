#pragma once

#include "CoreMinimal.h"

// Writes the TOML files the server reads (Assets.toml, Package.toml)
namespace NanosToml
{
	// A quoted and escaped TOML basic string
	FString String(const FString& Value);

	// A bare key when it only has letters, digits, dashes and underscores, else a quoted one
	FString Key(const FString& Value);

	// A multi-line array of strings, each item on its own line after ItemIndent, closed at the section's indentation
	FString StringArray(const TArray<FString>& Values, const FString& ItemIndent);

	// The [meta] section every package and Asset Pack starts with, version 1.0.0 when empty
	FString Meta(const FString& Title, const FString& Author, const FString& Version);

	// Saves as UTF-8 without a BOM, the encoding the server reads
	bool Save(const FString& Toml, const FString& Path);
}
