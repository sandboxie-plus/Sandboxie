/*
* group: system
* name: Diagnostic Data Monitor
* description: This script checks diagnostic events for known issues
*
*/


// todo

let box = sbie.getBox(boxName);

let events = box.getDiagLog();

sbie.logMessage("DiagnosticMonitor box: " + box.getName() + ", events: " + events.length);

for(let i = 0; i < events.length; i++)
{
  sbie.logMessage("Event " + events[i].eventId + ", data: " + events[i].eventData);
}

result = {isNotRelevant:true};

