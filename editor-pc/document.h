// The open document: the track being edited, its built form, selection and undo.
#pragma once
#include "render.h"
struct Editor {
    TrackDoc doc; std::optional<Built> built; std::string problem;      // problem: why the track cannot be built at all
    std::string selected, selectedPad, path;                            // path: where the document is saved, "" when it is not
    double softness = 2, speed = 9000, rideRow = 0, rideSide = 0;       // softness: how many neighbours follow a dragged point; speed in units per second, about what the original ships do
    bool riding = false, showPoints = true, changed = false; Renderer renderer; int shape = 0;    // shape: counts new documents, so the map fits itself again

    bool empty() const { return doc.points.empty(); }
    ControlPoint *point(); Pad *pad();
    void select(const std::string &point), selectPad(const std::string &pad);
    void open(TrackDoc, std::string path, bool changed);
    /// One undoable change. Between grab and release many changes make one undo step.
    void change(const char *name, const std::function<void(TrackDoc &)> &); void grab(); void release(const char *name);
    const char *undoName() const { return past.empty() ? nullptr : past.back().name; } const char *redoName() const { return future.empty() ? nullptr : future.back().name; }
    void undo() { step(past, future); } void redo() { step(future, past); } void saved(const std::string &p) { path = p; changed = false; savedDoc = doc; }
    void movePoint(const std::string &id, V3 to); void editPoint(const char *name, const std::function<void(ControlPoint &)> &); void editPad(const char *name, const std::function<void(Pad &)> &);
    void addPoint(double row), addNext(), deleteSelection(), addPad(Kind, Side), startHere();
    double nearestRow(V3, bool flat = false) const, viewRow() const; double rowOf(const ControlPoint &p) const { return doc.fresh ? nearestRow(p.pos) : p.key; } V3 padPlace(const Pad &) const;
    void lookDown(), ride(double row = -1), goTo(double row), refreshMarks();
private:
    struct Step { TrackDoc doc; const char *name; }; std::vector<Step> past, future; std::optional<TrackDoc> before; TrackDoc savedDoc;
    void rebuild(), record(TrackDoc, const char *), step(std::vector<Step> &, std::vector<Step> &);
};
