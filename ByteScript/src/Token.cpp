#include "ByteScript/Token.h"

#include <unordered_map>

namespace ByteScript
{
    std::string_view TokenKindName(const TokenKind kind)
    {
        switch (kind)
        {
            case TokenKind::Eof:              return "end of file";
            case TokenKind::Newline:          return "end of line";
            case TokenKind::Identifier:       return "identifier";
            case TokenKind::Integer:          return "integer literal";
            case TokenKind::Float:            return "float literal";
            case TokenKind::String:           return "string literal";

            case TokenKind::Let:              return "'let'";
            case TokenKind::Var:              return "'var'";
            case TokenKind::Fn:               return "'fn'";
            case TokenKind::If:               return "'if'";
            case TokenKind::Else:             return "'else'";
            case TokenKind::While:            return "'while'";
            case TokenKind::For:              return "'for'";
            case TokenKind::In:               return "'in'";
            case TokenKind::Match:            return "'match'";
            case TokenKind::Return:           return "'return'";
            case TokenKind::Break:            return "'break'";
            case TokenKind::Continue:         return "'continue'";
            case TokenKind::True:             return "'true'";
            case TokenKind::False:            return "'false'";
            case TokenKind::Null:             return "'null'";
            case TokenKind::This:             return "'this'";
            case TokenKind::As:               return "'as'";
            case TokenKind::Extends:          return "'extends'";
            case TokenKind::Class:            return "'class'";
            case TokenKind::Struct:           return "'struct'";
            case TokenKind::Enum:             return "'enum'";
            case TokenKind::Trait:            return "'trait'";
            case TokenKind::Implements:       return "'implements'";
            case TokenKind::Virtual:          return "'virtual'";
            case TokenKind::Override:         return "'override'";
            case TokenKind::Static:           return "'static'";
            case TokenKind::Private:          return "'private'";
            case TokenKind::Weak:             return "'weak'";
            case TokenKind::Signal:           return "'signal'";
            case TokenKind::Init:             return "'init'";
            case TokenKind::Wait:             return "'wait'";
            case TokenKind::Until:            return "'until'";

            case TokenKind::LeftParen:        return "'('";
            case TokenKind::RightParen:       return "')'";
            case TokenKind::LeftBrace:        return "'{'";
            case TokenKind::RightBrace:       return "'}'";
            case TokenKind::LeftBracket:      return "'['";
            case TokenKind::RightBracket:     return "']'";
            case TokenKind::Comma:            return "','";
            case TokenKind::Dot:              return "'.'";
            case TokenKind::DotDot:           return "'..'";
            case TokenKind::DotDotEqual:      return "'..='";
            case TokenKind::Colon:            return "':'";
            case TokenKind::Arrow:            return "'->'";
            case TokenKind::FatArrow:         return "'=>'";
            case TokenKind::At:               return "'@'";
            case TokenKind::Question:         return "'?'";
            case TokenKind::QuestionDot:      return "'?.'";
            case TokenKind::QuestionQuestion: return "'??'";

            case TokenKind::Plus:             return "'+'";
            case TokenKind::Minus:            return "'-'";
            case TokenKind::Star:             return "'*'";
            case TokenKind::Slash:            return "'/'";
            case TokenKind::Percent:          return "'%'";
            case TokenKind::Assign:           return "'='";
            case TokenKind::PlusAssign:       return "'+='";
            case TokenKind::MinusAssign:      return "'-='";
            case TokenKind::StarAssign:       return "'*='";
            case TokenKind::SlashAssign:      return "'/='";
            case TokenKind::PercentAssign:    return "'%='";
            case TokenKind::EqualEqual:       return "'=='";
            case TokenKind::BangEqual:        return "'!='";
            case TokenKind::Less:             return "'<'";
            case TokenKind::LessEqual:        return "'<='";
            case TokenKind::Greater:          return "'>'";
            case TokenKind::GreaterEqual:     return "'>='";
            case TokenKind::AmpAmp:           return "'&&'";
            case TokenKind::PipePipe:         return "'||'";
            case TokenKind::Bang:             return "'!'";
            case TokenKind::Amp:              return "'&'";
            case TokenKind::Pipe:             return "'|'";
            case TokenKind::Caret:            return "'^'";
            case TokenKind::Tilde:            return "'~'";
            case TokenKind::LessLess:         return "'<<'";
        }

        return "unknown token";
    }

    TokenKind LookupKeyword(const std::string_view text)
    {
        static const std::unordered_map<std::string_view, TokenKind> keywords =
        {
            { "let",        TokenKind::Let        },
            { "var",        TokenKind::Var        },
            { "fn",         TokenKind::Fn         },
            { "if",         TokenKind::If         },
            { "else",       TokenKind::Else       },
            { "while",      TokenKind::While      },
            { "for",        TokenKind::For        },
            { "in",         TokenKind::In         },
            { "match",      TokenKind::Match      },
            { "return",     TokenKind::Return     },
            { "break",      TokenKind::Break      },
            { "continue",   TokenKind::Continue   },
            { "true",       TokenKind::True       },
            { "false",      TokenKind::False      },
            { "null",       TokenKind::Null       },
            { "this",       TokenKind::This       },
            { "as",         TokenKind::As         },
            { "extends",    TokenKind::Extends    },
            { "class",      TokenKind::Class      },
            { "struct",     TokenKind::Struct     },
            { "enum",       TokenKind::Enum       },
            { "trait",      TokenKind::Trait      },
            { "implements", TokenKind::Implements },
            { "virtual",    TokenKind::Virtual    },
            { "override",   TokenKind::Override   },
            { "static",     TokenKind::Static     },
            { "private",    TokenKind::Private    },
            { "weak",       TokenKind::Weak       },
            { "signal",     TokenKind::Signal     },
            { "init",       TokenKind::Init       },
            { "wait",       TokenKind::Wait       },
            { "until",      TokenKind::Until      }
        };

        const auto it = keywords.find(text);
        return it != keywords.end() ? it->second : TokenKind::Identifier;
    }
}
