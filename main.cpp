#include "main.h"
#include "platform/platform.h"
#include <cstdlib>

struct Error {
	const std::string message;
	const std::string filePath;
	const std::string function;
	const std::string source;
	const std::string line;
};

static bool isCommandLine = true;
static bool isProgressBarActive = false;
static uint32_t filesSkipped = 0;

static struct {
	bool showHelp = false;
	bool silentAssertions = false;
	bool forceOverwrite = false;
	bool ignoreDebugInfo = false;
	bool minimizeDiffs = false;
	bool unrestrictedAscii = false;
	bool useChunknames = false;
	std::string inputPath;
	std::string outputPath;
	std::string extensionFilter;
} arguments;

struct Directory {
	const std::string path;
	std::vector<Directory> folders;
	std::vector<std::string> files;
};

static std::string string_to_lowercase(const std::string& string) {
	std::string lowercaseString = string;

	for (uint32_t i = lowercaseString.size(); i--;) {
		if (lowercaseString[i] < 'A' || lowercaseString[i] > 'Z') continue;
		lowercaseString[i] += 'a' - 'A';
	}

	return lowercaseString;
}

static std::string get_file_extension(const std::string& filePath) {
	size_t dotPos = filePath.find_last_of('.');
	if (dotPos == std::string::npos) return "";
	return filePath.substr(dotPos);
}

static std::string get_file_name(const std::string& filePath) {
	size_t slashPos = filePath.find_last_of("/\\");
	if (slashPos == std::string::npos) return filePath;
	return filePath.substr(slashPos + 1);
}

static std::string get_directory(const std::string& filePath) {
	size_t slashPos = filePath.find_last_of("/\\");
	if (slashPos == std::string::npos) return "";
	return filePath.substr(0, slashPos + 1);
}

static void find_files_recursively(Directory& directory) {
	std::vector<std::string> entries;
	platform::get_directory_entries(arguments.inputPath + directory.path, entries);
	
	for (const auto& entry : entries) {
		if (entry == "." || entry == "..") continue;
		
		std::string fullPath = arguments.inputPath + directory.path + entry;
		
		if (platform::is_directory(fullPath)) {
			directory.folders.emplace_back(Directory{ .path = directory.path + entry + "/" });
			find_files_recursively(directory.folders.back());
			if (!directory.folders.back().files.size() && !directory.folders.back().folders.size()) {
				directory.folders.pop_back();
			}
			continue;
		}

		if (!arguments.extensionFilter.size() || 
		    arguments.extensionFilter == string_to_lowercase(get_file_extension(entry))) {
			directory.files.emplace_back(entry);
		}
	}
}

static std::string sanitize_path(const std::string& path) {
	std::string sanitized;
	sanitized.reserve(path.size());
	for (char c : path) {
		if (c == '\\' ? false : (unsigned char)c < 0x20) continue;
		switch (c) {
		case '\\': sanitized += '/'; break;
		default:   sanitized += c; break;
		}
	}
	// Strip leading slashes
	size_t start = sanitized.find_first_not_of('/');
	if (start == std::string::npos) return "";
	return sanitized.substr(start);
}

static bool decompile_files_recursively(const Directory& directory) {
	platform::create_directories(arguments.outputPath + directory.path);
	std::string outputFile;

	for (uint32_t i = 0; i < directory.files.size(); i++) {
		std::string outputFilePath;

		Bytecode bytecode(arguments.inputPath + directory.path + directory.files[i]);

		if (arguments.useChunknames) {
			// Read bytecode header to get chunkname
			try {
				bytecode();
			} catch (const Error& error) {
				erase_progress_bar();
				if (arguments.silentAssertions) {
					print("\nError running " + error.function + "\nSource: " + error.source + ":" + error.line + "\n\n" + error.message);
					filesSkipped++;
					continue;
				}
				print("\nError running " + error.function + "\nSource: " + error.source + ":" + error.line +
				      "\nFile: " + error.filePath + "\n\n" + error.message);
				print("Options: [C]ancel, [R]etry, [S]kip file");
				char choice;
				while (true) {
					print("Enter choice (C/R/S): ");
					std::cin >> choice;
					choice = tolower(choice);
					if (choice == 'c' || choice == 'r' || choice == 's') break;
				}
				if (choice == 'c') return false;
				if (choice == 'r') {
					print("Retrying...");
					i--;
					continue;
				}
				print("File skipped.");
				filesSkipped++;
				continue;
			} catch (...) {
				print("\nUnknown exception reading bytecode header in file: " + std::string(arguments.inputPath + directory.path + directory.files[i]));
				if (arguments.silentAssertions) {
					filesSkipped++;
					continue;
				}
				throw;
			}

			if (bytecode.header.chunkname.size() > 0 && bytecode.header.chunkname[0] == '@') {
				// Strip the '@' prefix and use as output path
				std::string chunkPath = sanitize_path(bytecode.header.chunkname.substr(1));
				if (chunkPath.size()) {
					outputFilePath = arguments.outputPath + chunkPath;
				}
			}

			if (outputFilePath.empty()) {
				// Empty chunkname (stripped bytecode) or no '@' prefix: use unnamed/
				outputFile = directory.files[i];
				size_t dotPos = outputFile.find_last_of('.');
				if (dotPos != std::string::npos) {
					outputFile = outputFile.substr(0, dotPos);
				}
				outputFile += ".lua";
				outputFilePath = arguments.outputPath + "unnamed/" + directory.path + outputFile;
			}

			// Ensure output ends with .lua
			if (outputFilePath.size() < 4 || outputFilePath.substr(outputFilePath.size() - 4) != ".lua") {
				outputFilePath += ".lua";
			}

			// Create parent directories
			std::string parentDir = get_directory(outputFilePath);
			if (parentDir.size()) {
				platform::create_directories(parentDir);
			}
		} else {
			outputFile = directory.files[i];
			size_t dotPos = outputFile.find_last_of('.');
			if (dotPos != std::string::npos) {
				outputFile = outputFile.substr(0, dotPos);
			}
			outputFile += ".lua";
			outputFilePath = arguments.outputPath + directory.path + outputFile;
		}

		Ast ast(bytecode, arguments.ignoreDebugInfo, arguments.minimizeDiffs);
		Lua lua(bytecode, ast, outputFilePath, 
		        arguments.forceOverwrite, arguments.minimizeDiffs, arguments.unrestrictedAscii);

		try {
			print("--------------------\nInput file: " + bytecode.filePath + "\nReading bytecode...");
			if (!arguments.useChunknames) {
				bytecode();
			}
			print("Building ast...");
			ast();
			print("Writing lua source...");
			lua();
			print("Output file: " + lua.filePath);
		} catch (const Error& error) {
			erase_progress_bar();

			if (arguments.silentAssertions) {
				print("\nError running " + error.function + "\nSource: " + error.source + ":" + error.line + "\n\n" + error.message);
				filesSkipped++;
				continue;
			}

			print("\nError running " + error.function + "\nSource: " + error.source + ":" + error.line + 
			      "\nFile: " + error.filePath + "\n\n" + error.message);
			print("Options: [C]ancel, [R]etry, [S]kip file");
			
			char choice;
			while (true) {
				print("Enter choice (C/R/S): ");
				std::cin >> choice;
				choice = tolower(choice);
				if (choice == 'c' || choice == 'r' || choice == 's') break;
			}
			
			if (choice == 'c') return false;
			if (choice == 'r') {
				print("Retrying...");
				i--;
				continue;
			}
			print("File skipped.");
			filesSkipped++;
		} catch (...) {
			print("\nUnknown exception in file: " + std::string(arguments.inputPath + directory.path + directory.files[i]));
			throw;
		}
	}

	for (uint32_t i = 0; i < directory.folders.size(); i++) {
		if (!decompile_files_recursively(directory.folders[i])) return false;
	}

	return true;
}

static char* parse_arguments(const int& argc, char** const& argv) {
	if (argc < 2) return nullptr;
	arguments.inputPath = argv[1];
	
	bool isInputPathSet = true;

	if (arguments.inputPath.size() && arguments.inputPath.front() == '-') {
		arguments.inputPath.clear();
		isInputPathSet = false;
	}

	std::string argument;

	for (uint32_t i = isInputPathSet ? 2 : 1; i < argc; i++) {
		argument = argv[i];

		if (argument.size() >= 2 && argument.front() == '-') {
			if (argument[1] == '-') {
				argument = argument.c_str() + 2;

				if (argument == "extension") {
					if (i <= argc - 2) {
						i++;
						arguments.extensionFilter = argv[i];
						continue;
					}
				} else if (argument == "force_overwrite") {
					arguments.forceOverwrite = true;
					continue;
				} else if (argument == "help") {
					arguments.showHelp = true;
					continue;
				} else if (argument == "ignore_debug_info") {
					arguments.ignoreDebugInfo = true;
					continue;
				} else if (argument == "minimize_diffs") {
					arguments.minimizeDiffs = true;
					continue;
				} else if (argument == "organized") {
					arguments.useChunknames = true;
					continue;
				} else if (argument == "output") {
					if (i <= argc - 2) {
						i++;
						arguments.outputPath = argv[i];
						continue;
					}
				} else if (argument == "silent_assertions") {
					arguments.silentAssertions = true;
					continue;
				} else if (argument == "unrestricted_ascii") {
					arguments.unrestrictedAscii = true;
					continue;
				}
			} else if (argument.size() == 2) {
				switch (argument[1]) {
				case 'e':
					if (i > argc - 2) break;
					i++;
					arguments.extensionFilter = argv[i];
					continue;
				case 'f':
					arguments.forceOverwrite = true;
					continue;
				case '?':
				case 'h':
					arguments.showHelp = true;
					continue;
				case 'g':
				arguments.useChunknames = true;
				continue;
			case 'i':
					arguments.ignoreDebugInfo = true;
					continue;
				case 'm':
					arguments.minimizeDiffs = true;
					continue;
				case 'o':
					if (i > argc - 2) break;
					i++;
					arguments.outputPath = argv[i];
					continue;
				case 's':
					arguments.silentAssertions = true;
					continue;
				case 'u':
					arguments.unrestrictedAscii = true;
					continue;
				}
			}
		}

		return argv[i];
	}

	return nullptr;
}

static void wait_for_exit() {
	if (isCommandLine) return;
	print("Press Enter to exit.");
	std::cin.get();
}

int main(int argc, char* argv[]) {
	// Determine if running from command line
	// On Linux, we can check if stdin is a terminal
	isCommandLine = !isatty(STDIN_FILENO) || argc > 1;
	
	print(std::string(PROGRAM_NAME) + "\nCompiled on " + __DATE__);
	
	if (parse_arguments(argc, argv)) {
		print("Invalid argument: " + std::string(parse_arguments(argc, argv)) + "\nUse -? to show usage and options.");
		return EXIT_FAILURE;
	}
	
	if (arguments.showHelp) {
		print(
			"Usage: luajit-decompiler-v2 INPUT_PATH [options]\n"
			"\n"
			"Available options:\n"
			"  -h, -?, --help\t\tShow this message\n"
			"  -o, --output OUTPUT_PATH\tOverride default output directory\n"
			"  -e, --extension EXTENSION\tOnly decompile files with the specified extension\n"
			"  -s, --silent_assertions\tDisable assertion error pop-up window\n"
			"\t\t\t\t  and auto skip files that fail to decompile\n"
			"  -f, --force_overwrite\t\tAlways overwrite existing files\n"
			"  -i, --ignore_debug_info\tIgnore bytecode debug info\n"
			"  -m, --minimize_diffs\t\tOptimize output formatting to help minimize diffs\n"
			"  -g, --organized\t\tUse chunkname from bytecode to organize output files\n"
			"  -u, --unrestricted_ascii\tDisable default UTF-8 encoding and string restrictions"
		);
		return EXIT_SUCCESS;
	}
	
	if (!arguments.inputPath.size()) {
		print("No input path specified!");
		if (isCommandLine) return EXIT_FAILURE;
		
		print("Please enter the path to a valid LuaJIT bytecode file: ");
		std::getline(std::cin, arguments.inputPath);
		if (arguments.inputPath.empty()) return EXIT_FAILURE;
	}

	// Normalize path separators to forward slashes
	std::string normalizedInput = arguments.inputPath;
	for (auto& c : normalizedInput) {
		if (c == '\\') c = '/';
	}
	arguments.inputPath = normalizedInput;

	if (!arguments.outputPath.size()) {
		// Get executable directory
		std::string exeDir = platform::get_executable_directory();
		arguments.outputPath = exeDir + "output/";
	} else {
		if (!platform::path_exists(arguments.outputPath)) {
			print("Failed to open output path: " + arguments.outputPath);
			return EXIT_FAILURE;
		}

		if (!platform::is_directory(arguments.outputPath)) {
			print("Output path is not a folder!");
			return EXIT_FAILURE;
		}

		switch (arguments.outputPath.back()) {
		case '/':
		case '\\':
			break;
		default:
			arguments.outputPath += '/';
			break;
		}
	}

	if (arguments.extensionFilter.size()) {
		if (arguments.extensionFilter.front() != '.') {
			arguments.extensionFilter.insert(arguments.extensionFilter.begin(), '.');
		}
		arguments.extensionFilter = string_to_lowercase(arguments.extensionFilter);
	}

	if (!platform::path_exists(arguments.inputPath)) {
		print("Failed to open input path: " + arguments.inputPath);
		wait_for_exit();
		return EXIT_FAILURE;
	}

	Directory root;

	if (platform::is_directory(arguments.inputPath)) {
		switch (arguments.inputPath.back()) {
		case '/':
		case '\\':
			break;
		default:
			arguments.inputPath += '/';
			break;
		}

		find_files_recursively(root);

		if (!root.files.size() && !root.folders.size()) {
			print("No files " + (arguments.extensionFilter.size() ? "with extension " + arguments.extensionFilter + " " : "") + 
			      "found in path: " + arguments.inputPath);
			wait_for_exit();
			return EXIT_FAILURE;
		}
	} else {
		root.files.emplace_back(get_file_name(arguments.inputPath));
		arguments.inputPath = get_directory(arguments.inputPath);
	}

	try {
		if (!decompile_files_recursively(root)) {
			print("--------------------\nAborted!");
			wait_for_exit();
			return EXIT_FAILURE;
		}
	} catch (...) {
		throw;
	}

	print("--------------------\n" + (filesSkipped ? "Failed to decompile " + std::to_string(filesSkipped) + 
	     " file" + (filesSkipped > 1 ? "s" : "") + ".\n" : "") + "Done!");
	wait_for_exit();
	return EXIT_SUCCESS;
}

void print(const std::string& message) {
	std::cout << message << std::flush;
}

void print_progress_bar(const double& progress, const double& total) {
	static char PROGRESS_BAR[] = "\r[====================]";

	const uint8_t threshold = std::round(20 / total * progress);

	for (uint8_t i = 20; i--;) {
		PROGRESS_BAR[i + 2] = i < threshold ? '=' : ' ';
	}

	fwrite(PROGRESS_BAR, 1, sizeof(PROGRESS_BAR) - 1, stdout);
	fflush(stdout);
	isProgressBarActive = true;
}

void erase_progress_bar() {
	static constexpr char PROGRESS_BAR_ERASER[] = "\r                      \r";

	if (!isProgressBarActive) return;
	fwrite(PROGRESS_BAR_ERASER, 1, sizeof(PROGRESS_BAR_ERASER) - 1, stdout);
	fflush(stdout);
	isProgressBarActive = false;
}

void assert(const bool& assertion, const std::string& message, const std::string& filePath, 
            const std::string& function, const std::string& source, const uint32_t& line) {
	if (!assertion) throw Error{
		.message = message,
		.filePath = filePath,
		.function = function,
		.source = source,
		.line = std::to_string(line)
	};
}

std::string byte_to_string(const uint8_t& byte) {
	char string[] = "0x00";
	uint8_t digit;
	
	for (uint8_t i = 2; i--;) {
		digit = (byte >> i * 4) & 0xF;
		string[3 - i] = digit >= 0xA ? 'A' + digit - 0xA : '0' + digit;
	}

	return string;
}