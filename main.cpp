#include <iostream>
#include <string>
#include <vector>
#include <queue>
#include <set>
#include <sstream>
#include <algorithm> 
#include <fstream>
#include <thread>      // Added for sleep
#include <chrono>      // Added for sleep
#include <curl/curl.h>
#include <gumbo.h>
#include <windows.h>   // Required for opening the browser
#include "SearchIndex.h"

// Callback for CURL to handle the downloaded HTML data
size_t WriteCallback(void* contents, size_t size, size_t nmemb, std::string* s) {
    size_t newLength = size * nmemb;
    try {
        s->append((char*)contents, newLength);
    } catch (std::bad_alloc& e) {
        return 0; 
    }
    return newLength;
}

// Downloads HTML content from a URL
std::string downloadPage(std::string url) {
    CURL* curl = curl_easy_init();
    std::string html;
    if (curl) {
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &html);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L); 
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "Mozilla/5.0 (Windows NT 10.0; Win64; x64)");

        CURLcode res = curl_easy_perform(curl);
        if(res != CURLE_OK) {
            std::cerr << "CURL failed for " << url << ": " << curl_easy_strerror(res) << std::endl;
        }
        curl_easy_cleanup(curl);
    }
    return html;
}

// Extracts the actual <title> tag text from a page
std::string extractTitle(GumboNode* node) {
    if (node->type != GUMBO_NODE_ELEMENT) return "";
    
    if (node->v.element.tag == GUMBO_TAG_TITLE && node->v.element.children.length > 0) {
        GumboNode* title_text = static_cast<GumboNode*>(node->v.element.children.data[0]);
        if (title_text->type == GUMBO_NODE_TEXT) return title_text->v.text.text;
    }

    GumboVector* children = &node->v.element.children;
    for (unsigned int i = 0; i < children->length; ++i) {
        std::string title = extractTitle(static_cast<GumboNode*>(children->data[i]));
        if (!title.empty()) return title;
    }
    return "";
}

// Extracts visible text for indexing
void extractText(GumboNode* node, std::string& outText) {
    if (node->type == GUMBO_NODE_TEXT) {
        outText += node->v.text.text;
        outText += " ";
        return;
    }
    if (node->type == GUMBO_NODE_ELEMENT && 
        node->v.element.tag != GUMBO_TAG_SCRIPT && 
        node->v.element.tag != GUMBO_TAG_STYLE) {
        GumboVector* children = &node->v.element.children;
        for (unsigned int i = 0; i < children->length; ++i) 
            extractText(static_cast<GumboNode*>(children->data[i]), outText);
    }
}

// Extracts links and converts relative paths to full URLs
void extractLinks(GumboNode* node, std::queue<std::string>& links) {
    if (node->type != GUMBO_NODE_ELEMENT) return;
    if (node->v.element.tag == GUMBO_TAG_A) {
        GumboAttribute* href = gumbo_get_attribute(&node->v.element.attributes, "href");
        if (href) {
            std::string link = href->value;
            if (!link.empty() && link.front() == '/') link = "https://www.espn.com" + link;
            if (link.find("espn.com") != std::string::npos) links.push(link); 
        }
    }
    GumboVector* children = &node->v.element.children;
    for (unsigned int i = 0; i < children->length; ++i) 
        extractLinks(static_cast<GumboNode*>(children->data[i]), links);
}

// Generates the HTML Frontend and triggers Windows to open it
void createWebPage(const std::vector<std::pair<std::string, std::string>>& results, std::string query) {
    std::ofstream html("index.html");
    html << "<!DOCTYPE html><html><head><title>Search: " << query << "</title><style>"
         << "body { font-family: 'Segoe UI', sans-serif; background: #f0f2f5; padding: 40px; color: #333; }"
         << "h1 { color: #cc0000; border-bottom: 2px solid #ddd; padding-bottom: 10px; }"
         << ".card { background: white; padding: 20px; margin-bottom: 15px; border-left: 6px solid #cc0000; border-radius: 4px; box-shadow: 0 2px 4px rgba(0,0,0,0.1); transition: 0.3s; }"
         << ".card:hover { transform: translateX(5px); box-shadow: 0 4px 8px rgba(0,0,0,0.2); }"
         << "a { color: #1a0dab; text-decoration: none; font-size: 1.25em; font-weight: bold; }"
         << "a:hover { text-decoration: underline; }"
         << "p { color: #006621; font-size: 0.95em; margin: 8px 0 0 0; word-break: break-all; }"
         << "</style></head><body>"
         << "<h1>ESPN Results for: " << query << "</h1>";

    for (const auto& res : results) {
        html << "<div class='card'>"
             << "<a href='" << res.second << "' target='_blank'>" << res.first << "</a>"
             << "<p>" << res.second << "</p>"
             << "</div>";
    }
    html << "</body></html>";
    html.close();

    // Forces Windows to open the file in your default browser
    ShellExecuteA(NULL, "open", "index.html", NULL, NULL, SW_SHOWNORMAL);
}

int main() {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    SearchIndex index;
    std::queue<std::string> frontier;
    std::set<std::string> visited;

    frontier.push("https://www.espn.com");
    std::cout << "Starting Search Engine Crawler... (Indexing 20 pages)\n";
    int count = 0;
    
    while (!frontier.empty() && count < 20) {
        std::string url = frontier.front();
        frontier.pop();
        if (visited.count(url)) continue;
        visited.insert(url);

        // Add a small delay to avoid being blocked or timing out
        std::this_thread::sleep_for(std::chrono::milliseconds(500));

        std::string htmlContent = downloadPage(url);
        if (htmlContent.empty()) continue;

        GumboOutput* output = gumbo_parse(htmlContent.c_str());
        
        // 1. Get the actual Title
        std::string pageTitle = extractTitle(output->root);
        if(pageTitle.empty()) pageTitle = "ESPN Sports News";

        // 2. Save Page and get ID
        long long pId = index.savePage(url, pageTitle);

        // 3. Extract Text for indexing
        std::string pageText;
        extractText(output->root, pageText);
        std::stringstream ss(pageText);
        std::string word;
        std::vector<std::string> words;
        while (ss >> word) {
            word.erase(std::remove_if(word.begin(), word.end(), ::ispunct), word.end());
            std::transform(word.begin(), word.end(), word.begin(), ::tolower);
            if (!word.empty()) words.push_back(word);
        }
        index.indexWords(pId, words);

        // 4. Find new links
        extractLinks(output->root, frontier);
        gumbo_destroy_output(&kGumboDefaultOptions, output);
        
        std::cout << "[" << ++count << "] Indexed: " << pageTitle << std::endl;
    }

    std::cout << "\nIndexing complete! Search engine is ready.\n";
    
    std::string query;
    while (true) {
        std::cout << "\nEnter search term (or 'exit'): ";
        std::cin >> query;
        if (query == "exit") break;
        
        // Use the SearchIndex to find pages
        std::vector<std::pair<std::string, std::string>> results = index.search(query);

        if (results.empty()) {
            std::cout << "No matching pages found for: " << query << std::endl;
        } else {
            std::cout << "Found " << results.size() << " matches. Opening browser..." << std::endl;
            createWebPage(results, query);
        }
    }

    curl_global_cleanup();
    return 0;
}