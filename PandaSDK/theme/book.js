// What a page of the book does in the browser. A page reads the same without it: the code of every
// language is shown one after another, the keys are the ones of macOS.
"use strict";

const root = document.documentElement;

function remember(key, value) {
    try { localStorage.setItem(key, value); } catch (error) {}
}

function remembered(key) {
    try { return localStorage.getItem(key); } catch (error) { return null; }
}

function make(tag, className, text) {
    const element = document.createElement(tag);
    element.className = className;
    if (text) { element.textContent = text; }
    return element;
}

// The theme, one choice with the site.
document.getElementById("theme-toggle").addEventListener("click", () => {
    root.dataset.theme = root.dataset.theme === "dark" ? "light" : "dark";
    remember("panda-theme", root.dataset.theme);
});

// The contents: a drawer on a narrow screen; a group opens at a click on its name.
const contents = document.getElementById("contents");
document.getElementById("menu-toggle").addEventListener("click", () => root.classList.toggle("menu-open"));
document.getElementById("content").addEventListener("click", () => root.classList.remove("menu-open"));
contents.querySelectorAll(".chapter-item").forEach(item => {
    if (!item.querySelector(":scope > .toggle")) { return; }
    item.classList.add("group");
    item.addEventListener("click", event => {
        if (!event.target.closest("a[href]")) { item.classList.toggle("expanded"); }
    });
});

// Where the page is: "Start", "Reference / Scripts".
const current = contents.querySelector("a.active");
function placeOf(link) {
    const section = link.closest("ol.section");
    const item = section ? section.parentElement.previousElementSibling : link.closest(".chapter-item");
    let part = item;
    while (part && !part.matches(".part-title")) { part = part.previousElementSibling; }
    if (!part) { return ""; }
    return section ? part.textContent + " / " + item.firstElementChild.textContent : part.textContent;
}
if (current) {
    document.getElementById("place").textContent = placeOf(current) || "\u00a0";
    current.scrollIntoView({ block: "center" });
}

// The keys of the reader's own keyboard.
if (!/Mac|iPhone|iPad/.test(navigator.platform)) {
    const names = { "⌃": "Ctrl", "⌘": "Ctrl", "⌥": "Alt", "⇧": "Shift" };
    const order = ["Ctrl", "Alt", "Shift"];
    document.querySelectorAll("main kbd").forEach(key => {
        const marks = [...key.textContent].filter(mark => names[mark]).map(mark => names[mark]);
        const rest = key.textContent.replace(/[⌃⌘⌥⇧]/g, "");
        key.textContent = [...order.filter(name => marks.includes(name)), ...(rest ? [rest] : [])].join("+");
    });
}

// Code: the colors, the button that copies, the switch between the languages of a script.
hljs.registerLanguage("zig", () => ({
    keywords: {
        keyword: "const var fn pub struct enum union error try catch if else while for switch return defer errdefer comptime inline export extern test and or orelse break continue unreachable usingnamespace align packed",
        literal: "true false null undefined",
    },
    contains: [
        hljs.C_LINE_COMMENT_MODE, hljs.QUOTE_STRING_MODE, hljs.C_NUMBER_MODE,
        { className: "string", begin: /\\\\/, end: /$/ },
        { className: "built_in", begin: /@[A-Za-z]\w*/ },
    ],
}));
hljs.registerLanguage("cmake", () => ({
    case_insensitive: true,
    keywords: { keyword: "if elseif else endif foreach endforeach function endfunction macro endmacro set include add_subdirectory" },
    contains: [
        hljs.HASH_COMMENT_MODE, hljs.QUOTE_STRING_MODE, hljs.NUMBER_MODE,
        { className: "keyword", begin: /\b[a-z_]+(?=\s*\()/ },
    ],
}));
hljs.registerAliases(["hlsl"], { languageName: "cpp" });

const languageOf = code => (/\blanguage-([\w+]+)/.exec(code.className) || [])[1];
document.querySelectorAll("main pre > code").forEach(code => {
    const language = languageOf(code);
    if (language && hljs.getLanguage(language)) { hljs.highlightBlock(code); }
    const button = make("button", "copy", "Copy");
    button.type = "button";
    button.addEventListener("click", () => navigator.clipboard.writeText(code.textContent).then(() => {
        button.textContent = "Copied";
        setTimeout(() => { button.textContent = "Copy"; }, 1200);
    }));
    code.parentElement.append(button);
});

const LANGUAGES = { cpp: "C++", c: "C", swift: "Swift", rust: "Rust", zig: "Zig" };
const switches = [...document.querySelectorAll("main .langs")];
function showLanguage(chosen) {
    switches.forEach(group => {
        const blocks = [...group.querySelectorAll("pre")];
        const shown = blocks.find(block => block.dataset.language === chosen) || blocks[0];
        blocks.forEach(block => { block.hidden = block !== shown; });
        group.querySelectorAll(".tabs button").forEach(tab => {
            tab.setAttribute("aria-pressed", String(tab.dataset.language === shown.dataset.language));
        });
    });
}
switches.forEach(group => {
    const tabs = make("div", "tabs");
    group.querySelectorAll("pre").forEach(block => {
        block.dataset.language = languageOf(block.firstElementChild);
        const tab = make("button", "", LANGUAGES[block.dataset.language]);
        tab.type = "button";
        tab.dataset.language = block.dataset.language;
        tab.addEventListener("click", () => {
            remember("panda-docs-language", tab.dataset.language);
            showLanguage(tab.dataset.language);
        });
        tabs.append(tab);
    });
    group.prepend(tabs);
    group.classList.add("ready");
});
showLanguage(remembered("panda-docs-language"));
