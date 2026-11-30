#include "OptionsFile.h"
#include <stdio.h>
#include <string.h>

OptionsFile::OptionsFile() {
#ifdef __APPLE__
	settingsPath = "./Documents/options.txt";
#elif defined(ANDROID)
	settingsPath = "options.txt";
#else
	settingsPath = "options.txt";
#endif
}

void OptionsFile::save(const StringVector& settings) {
	FILE* pFile = fopen(settingsPath.c_str(), "w");
	if(pFile != NULL) {
		for(StringVector::const_iterator it = settings.begin(); it != settings.end(); ++it) {
			fprintf(pFile, "%s\n", it->c_str());
		}
		fclose(pFile);
	}
}

StringVector OptionsFile::getOptionStrings() {
	StringVector returnVector;
	// NOTE: must be opened for READING. (It used to be opened with "w", which wiped
	// the file on every call and returned nothing, so no setting was ever loaded.)
	FILE* pFile = fopen(settingsPath.c_str(), "r");
	if(pFile != NULL) {
		char lineBuff[256];
		while(fgets(lineBuff, sizeof lineBuff, pFile)) {
			std::string line(lineBuff);
			// strip trailing newline / carriage return
			while(!line.empty() && (line[line.size()-1] == '\n' || line[line.size()-1] == '\r'))
				line.erase(line.size()-1);
			// "key:value" -> two entries (key, value), which is what Options::update() expects
			std::string::size_type sep = line.find(':');
			if(sep == std::string::npos || sep == 0)
				continue;
			returnVector.push_back(line.substr(0, sep));
			returnVector.push_back(line.substr(sep + 1));
		}
		fclose(pFile);
	}
	return returnVector;
}
