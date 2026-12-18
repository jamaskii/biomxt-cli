#pragma once
#include <string>
#include <vector>
#include <stdexcept>
#include <iostream>
#include <optional>
#include <chrono>
#include "biomxt/cli/utils/display_string.hpp"

#ifdef _WIN32
#include <windows.h>
#endif


namespace cliapp {

    class ConsoleHelper {
        public:

            /**
             * @brief Get console encoding.
             * @return Encoding Console encoding.
             */
            static biomxt::cli::DisplayString::Encoding get_console_encoding() {

                // Detect console encoding from Windows console output page
                #ifdef _WIN32
                    UINT cp = GetConsoleOutputCP();
                    if (cp == 65001) return biomxt::cli::DisplayString::Encoding::UTF8;
                    if (cp == 936)   return biomxt::cli::DisplayString::Encoding::GBK;
                #endif

                const char* lang = getenv("LANG");
                if (lang) {
                    std::string e = lang;
                    if (e.find("UTF-8") != e.npos) return biomxt::cli::DisplayString::Encoding::UTF8;
                    if (e.find("GBK") != e.npos)   return biomxt::cli::DisplayString::Encoding::GBK;
                }

                return biomxt::cli::DisplayString::Encoding::UNKNOWN;
            }

            /**
             * @brief Print a string with visual width alignment.
             * @param text Text to print.
             * @param width Target visual width.
             * @param padding_left Left padding.
             * @param padding_right Right padding.
             */
            static void printw(const std::string& text, size_t width, size_t padding_left = 0, size_t padding_right = 0) {
                biomxt::cli::DisplayString cs(text);
                const std::string limited = cs.limit_width(width, biomxt::cli::DisplayString::EllipsisPos::MIDDLE);
                const size_t visual_width = biomxt::cli::DisplayString(limited).get_visual_width();
                std::cout << std::string(padding_left, ' ');
                std::cout << limited;
                if (visual_width < width) std::cout << std::string(width - visual_width, ' ');
                std::cout << std::string(padding_right, ' ');
            }
    };

    inline uint64_t get_timestamp() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    }


    class Option {
        friend class App;
        friend class Command;

        protected:
            bool _provided = false;
            mutable std::vector<std::string> _values;

        public:
            const std::string name;
            const std::string short_name;
            const std::string description;
            const std::string default_value;
            const bool required;
            const bool require_value;

            // Factory methods
            static Option option_with_value(const std::string& name, const std::string& short_name, const std::string& description, const std::string& default_value) {
                return Option(name, short_name, description, default_value, false, true);
            }

            static Option option_required(const std::string& name, const std::string& short_name, const std::string& description) {
                return Option(name, short_name, description, "", true, true);
            }

            static Option option_without_value(const std::string& name, const std::string& short_name, const std::string& description) {
                return Option(name, short_name, description, "", false, false);
            }

            // Accessors
            const std::vector<std::string>& values() const {
                if (!_provided) {
                    _values.clear();
                    _values.push_back(default_value);
                }
                return _values;
            }

            bool provided() const noexcept { return _provided; }

        private:
            Option(const std::string& name, const std::string& short_name, const std::string& description, const std::string& default_value, bool required, bool require_value)
                : name(name), short_name(short_name), description(description), default_value(default_value), required(required), require_value(require_value) {}
    };


    class Argument {
        friend class App;
        friend class Command;

        protected:
            bool _provided = false;
            std::string _value;

        public:
            const std::string name;
            const std::string description;
            
            Argument(const std::string& name, const std::string& description)
                : name(name), description(description) {}
            
            // Accessors
            const std::string& value() const noexcept { return _value; }
            bool provided() const noexcept { return _provided; }
    };


    class AcceptOption {
        friend class Command;
        friend class App;
        protected:
            std::vector<Option> _options;
        public:
            AcceptOption() = default;
            ~AcceptOption() = default;
            bool add_option(Option option) {
                for (Option& opt : _options) {
                    if (opt.name == option.name || opt.short_name == option.short_name) {
                        return false;
                    }
                }
                _options.push_back(std::move(option));
                return true;
            }
            const Option* get_option(const std::string& name_or_short_name) const noexcept {
                for (const Option& option : _options) {
                    if (option.name == name_or_short_name || option.short_name == name_or_short_name) {
                        return &option;
                    }
                }
                return nullptr;
            }
    };


    class AcceptArgument {
        friend class Command;
        friend class App;
        protected:
            std::vector<Argument> _arguments;
        public:
            AcceptArgument() = default;
            ~AcceptArgument() = default;
            bool add_argument(Argument argument) {
                for (Argument& arg : _arguments) {
                    if (arg.name == argument.name) {
                        return false;
                    }
                }
                _arguments.push_back(std::move(argument));
                return true;
            }
            const Argument* get_argument(const std::string& name) const noexcept {
                for (const Argument& argument : _arguments) {
                    if (argument.name == name) {
                        return &argument;
                    }
                }
                return nullptr;
            }
    };


    class Command : public AcceptArgument, public AcceptOption {
        friend class App;

        protected:
            bool _provided = false;
            bool _help_requested = false;

        public:
            const std::string name;
            const std::string description;

            Command(std::string name, std::string description)
                : name(name), description(description) {}

            bool help_requested() const noexcept { return _help_requested; }

            void print_help(std::string app_name) const {
                std::cout << "Usage: " << app_name << " " << name;
                if (!_arguments.empty()) std::cout << " [arguments]";
                if (!_options.empty()) std::cout << " [options]";
                std::cout << std::endl;

                std::vector<biomxt::cli::DisplayString> names;
                std::vector<std::string> descs;

                // Calculate max name width
                size_t max_name_width = 0;
                for (const Argument& arg : _arguments) {
                    biomxt::cli::DisplayString name = biomxt::cli::DisplayString("  " + arg.name);
                    if (name.get_visual_width() > max_name_width) max_name_width = name.get_visual_width();
                    names.push_back(name);
                    descs.push_back(arg.description);
                }
                for (const Option& opt : _options) {
                    biomxt::cli::DisplayString name = biomxt::cli::DisplayString("  " + opt.name + ", " + opt.short_name);
                    if (name.get_visual_width() > max_name_width) max_name_width = name.get_visual_width();
                    names.push_back(name);
                    descs.push_back((opt.required ? "[required] " : "[optional] ") + opt.description);
                }
                const bool can_use_short_help = get_option("-h") == nullptr;
                biomxt::cli::DisplayString help_name = biomxt::cli::DisplayString(can_use_short_help ? "  --help, -h" : "  --help");
                if (help_name.get_visual_width() > max_name_width) max_name_width = help_name.get_visual_width();
                names.push_back(help_name);
                descs.push_back("Print help message");

                // Print arguments
                std::cout << "\nArguments:\n";
                for (size_t i=0; i<_arguments.size(); i++) {
                    std::cout << names[i].fix_width(max_name_width+4) << descs[i] << std::endl;
                }

                // Print options
                std::cout << "\nOptions:\n";
                for (size_t i=_arguments.size(); i<names.size(); i++) {
                    std::cout << names[i].fix_width(max_name_width+4) << descs[i] << std::endl;
                }

                
            }

            bool parse(int argc, char* argv[], std::string app_name) {
                // Clear arguments and options provided status
                _provided = false;
                _help_requested = false;
                for (Argument& argument : _arguments) {
                    argument._provided = false;
                    argument._value = "";
                }
                for (Option& option : _options) {
                    option._provided = false;
                    option._values.clear();
                }
                // Skip argv[0]: executable name, 
                // Skip argv[1]: command name
                for (size_t i = 2; i < argc; i++) {
                    // Built-in help option (not shown in _options so it must be
                    // handled before regular option matching).
                    const std::string token = argv[i];
                    const bool short_help_available = get_option("-h") == nullptr;
                    if (token == "--help" || (token == "-h" && short_help_available)) {
                        _help_requested = true;
                        print_help(app_name);
                        return true;
                    }

                    // Option
                    
                    if (argv[i][0] == '-') {
                        bool opt_matched = false;
                        for (Option& option : _options) {
                            if (option.name == argv[i] || option.short_name == argv[i]) {
                                opt_matched = true;
                                option._provided = true;
                                if (option.require_value) {
                                    // Current option requires a value, but the next argv is an option or the end of argv
                                    if (i + 1 >= argc || argv[i + 1][0] == '-') {
                                        std::cerr << "Error: Option " << argv[i] << " requires a value" << std::endl;
                                        print_help(app_name);
                                        return false;
                                    }
                                    option._values.push_back(argv[i + 1]);
                                    i++;
                                    
                                }
                                break;
                            }
                        }
                        if (!opt_matched) {
                            std::cerr << "Error: Unknown option: " << argv[i] << std::endl;
                            print_help(app_name);
                            return false;
                        }
                    }
                    
                    
                    // Argument
                    else {
                        bool argv_used = false;
                        for (Argument& argument : _arguments) {
                            if (!argument._provided) {
                                argument._value = argv[i];
                                argument._provided = true;
                                argv_used = true;
                                break;
                            }
                        }

                        if (!argv_used) {
                            std::cerr << "Warning: Unused argument: \"" << argv[i] << "\"" << std::endl;
                        }
                    }
                }

                // Scan complete, check if required arguments and options are provided
                for (const Argument& argument : _arguments) {
                    if (!argument._provided) {
                        std::cerr << "Error: Argument <" << argument.name << "> is required" << std::endl;
                        print_help(app_name);
                        return false;
                    }
                }
                for (const Option& option : _options) {
                    if (option.required && !option._provided) {
                        std::cerr << "Error: Option [" << option.name << "] is required" << std::endl;
                        print_help(app_name);
                        return false;
                    }
                }

                _provided = true;
                return true;
            }

            // Accessors
            bool provided() const noexcept { return _provided; }

    };


    class App : public AcceptOption {
        friend class Command;
        friend class AcceptArgument;
        friend class AcceptOption;

        private:
            bool _parsed = false;
            bool _help_printed = false;
            std::vector<Command*> _commands;
            std::string _executable_name;

        public:
            const std::string name;
            const std::string version;
            const std::string description;
            
            App(std::string name, std::string version, std::string description)
                : name(name), version(version), description(description) {}

            bool help_printed() const noexcept { return _help_printed; }

            // Disable copy constructor and assignment operator
            App(const App&) = delete;
            App& operator=(const App&) = delete;
            
            bool add_command(Command* command) noexcept { 
                if (command) {
                    for (Command* cmd : this->_commands) {
                        if (cmd->name == command->name) {
                            return false;
                        }
                    }
                    this->_commands.push_back(command);
                }
                return true;
            }

            bool parse(int argc, char* argv[]) {
                // -----------------------------------------------------------
                // Prepare for parsing
                // -----------------------------------------------------------
                
                // Clear flags of commands and options
                _help_printed = false;
                for (Command* command : this->_commands) {
                    command->_provided = false;
                    command->_help_requested = false;
                }
                for (Option& option : this->_options) {
                    option._provided = false;
                    option._values.clear();
                }

                // The first argv is the executable name
                _executable_name = argv[0];

                // If argc is 1, means no command or option provided
                if (argc == 1) {
                    print_help();
                    return false;
                }

                // -----------------------------------------------------------
                // Pick up command
                // -----------------------------------------------------------
                Command* user_command = nullptr;
                for (Command* command : this->_commands) {
                    if (command->name == argv[1]) {
                        user_command = command;
                        user_command->_provided = true;
                        break;
                    }
                }

                // -----------------------------------------------------------
                // Branch A: Command matched, pass the argv to the command
                // -----------------------------------------------------------
                if (user_command) {
                    const bool ok = user_command->parse(argc, argv, name);
                    if (user_command->help_requested()) _help_printed = true;
                    return ok;
                }


                // -----------------------------------------------------------
                // Branch B: No command matched
                // -----------------------------------------------------------

                // If argv[1] is not option, means unknown command provided
                if (argv[1][0] != '-') {
                    std::cerr << "Error: Unknown command: " << argv[1] << std::endl;
                    print_help();
                    return false;
                }

                // Pick up options
                for (size_t i = 1; i < argc; i++) {
                    bool argv_valid = false;
                    for (Option& option : this->_options) {
                        if (option.name == argv[i] || option.short_name == argv[i]) {
                            if (option.require_value) {
                                // Current option requires a value, 
                                // but the next argv is an option or reach the end of argv
                                if (i + 1 >= argc || argv[i + 1][0] == '-') {
                                    std::cerr << "Error: Option " << argv[i] << " requires a value" << std::endl;
                                    print_help();
                                    return false;
                                }
                                option._values.push_back(argv[i + 1]);
                                i++;
                            }
                            option._provided = true;
                            argv_valid = true;
                            break;
                        }
                    }
                    if (!argv_valid) {
                        std::cerr << "Warning: Unknown option: " << argv[i] << std::endl;
                        if (i + 1 < argc && argv[i + 1][0] != '-') {
                            i++;
                        }
                    }
                }


                // Check if at least one option is provided
                bool at_least_one_option = false;
                for (Option& opt : _options) {
                    if (opt._provided) {
                        at_least_one_option = true;
                        break;
                    }
                }
                if (!at_least_one_option) {
                    print_help();
                    return false;
                }
                
                // No error, return true
                _parsed = true;
                return true;
            }

            void print_help() const {
                std::cout << "Usage: " << name << " <command> [arguments] [options]" << std::endl;
                std::cout << "Description: " << description << std::endl;

                std::vector<biomxt::cli::DisplayString> names;
                std::vector<std::string> descs;

                // Calculate max name width
                size_t max_name_width = 0;
                for (const Command* cmd : _commands) {
                    biomxt::cli::DisplayString name = biomxt::cli::DisplayString(cmd->name);
                    if (name.get_visual_width() > max_name_width) max_name_width = name.get_visual_width();
                    names.push_back(name);
                    descs.push_back(cmd->description);
                }
                for (const Option& opt : _options) {
                    biomxt::cli::DisplayString name = biomxt::cli::DisplayString(opt.name + ", " + opt.short_name);
                    if (name.get_visual_width() > max_name_width) max_name_width = name.get_visual_width();
                    names.push_back(name);
                    descs.push_back(opt.description);
                } 

                // Print commands
                std::cout << "\nCommands:\n";
                for (size_t i=0; i<_commands.size(); i++) {
                    std::cout << "  " << names[i].fix_width(max_name_width+4) << descs[i] << std::endl;
                }

                // Print options
                std::cout << "\nOptions:\n";
                for (size_t i=_commands.size(); i<names.size(); i++) {
                    std::cout << "  " << names[i].fix_width(max_name_width+4) << descs[i] << std::endl;
                }
            }

    };

}
