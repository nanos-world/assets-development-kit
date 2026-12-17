#include "NanosToml.h"
#include "Misc/FileHelper.h"

FString NanosToml::String(const FString& Value)
{
	FString Result = TEXT("\"");

	for (const TCHAR Char : Value)
	{
		switch (Char)
		{
		case TEXT('\\'): Result += TEXT("\\\\"); break;
		case TEXT('"'): Result += TEXT("\\\""); break;
		case TEXT('\n'): Result += TEXT("\\n"); break;
		case TEXT('\r'): Result += TEXT("\\r"); break;
		case TEXT('\t'): Result += TEXT("\\t"); break;
		default:

			// Other control characters are only valid escaped
			if (Char < 0x20 || Char == 0x7F)
				Result += FString::Printf(TEXT("\\u%04X"), static_cast<uint32>(Char));
			else
				Result.AppendChar(Char);
		}
	}

	return Result + TEXT("\"");
}

FString NanosToml::Key(const FString& Value)
{
	if (Value.IsEmpty())
		return TEXT("\"\"");

	for (const TCHAR Char : Value)
	{
		if (!(Char <= 127 && (FChar::IsAlnum(Char) || Char == TEXT('_') || Char == TEXT('-'))))
			return String(Value);
	}

	return Value;
}

FString NanosToml::StringArray(const TArray<FString>& Values, const FString& ItemIndent)
{
	FString Result = TEXT("[\n");

	for (const FString& Value : Values)
		Result += ItemIndent + String(Value) + TEXT(",\n");

	return Result + TEXT("    ]");
}

FString NanosToml::Meta(const FString& Title, const FString& Author, const FString& Version)
{
	FString Toml = TEXT("# vault configurations\n[meta]\n");
	Toml += TEXT("    title =                 ") + String(Title) + TEXT("\n");
	Toml += TEXT("    author =                ") + String(Author) + TEXT("\n");
	Toml += TEXT("    version =               ") + String(Version.IsEmpty() ? TEXT("1.0.0") : Version) + TEXT("\n\n");
	return Toml;
}

bool NanosToml::Save(const FString& Toml, const FString& Path)
{
	return FFileHelper::SaveStringToFile(Toml, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
