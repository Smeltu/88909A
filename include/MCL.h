#ifndef __MCL__
#define __MCL__

#include "Tracker.h"
#include <iostream>
#include <vector>
#include <array>
#include <set>
#include <cmath>
#include <random>
#include "distanceSub.h"

using namespace vex;

inline double deg2rad(double deg) { return deg * M_PI / 180.0; }
inline double rad2deg(double rad) { return rad * 180.0 / M_PI; }

// map objects
struct Circle {
    double x, y, r;
    Circle(double X, double Y, double R): x(X), y(Y), r(R) {}
};

struct Segment {
    double x1, y1, x2, y2;
    Segment(double X1, double Y1, double X2, double Y2): x1(X1), y1(Y1), x2(X2), y2(Y2) {}
};

// spatial partition
struct Cell {
    std::vector<int> segmentIds;
    std::vector<int> circleIds;
};

struct FieldMap {
    std::vector<Circle> circles;
    std::vector<Segment> segments;
    std::array<std::array<Cell, 18>, 18> grid;
    std::set<int> tempCircleIds;
    std::set<int> tempSegmentIds;
};

// sensor with values relative to robot pose
struct Sensor {
    double dx, dy;
    double angleDeg;
    Sensor(double X=0, double Y=0, double A=0): dx(X), dy(Y), angleDeg(A) {}
};

// particle
struct Pose {
    double x, y, headingDeg, weight, logW;
    Pose(double X=0, double Y=0, double H=0): x(X), y(Y), headingDeg(H), weight(1.0), logW(0.0) {}
};

class MCL {
private:
    Tracker &tracker;
    vex::task* mclTask = nullptr;
    std::vector<Pose> particles;
    FieldMap mapDefault;
    FieldMap mapBack;
    std::vector<int> sensorMapIndex;
    distanceSub & dLeft;
    distanceSub & dFront;
    distanceSub & dRight;

    Pose adjustedDeadReckoning = Pose(0, 0, 90);
    double accDx = 0.0;
    double accDy = 0.0;

    bool running = false;
    double lastAxial;
    double lastLateral;
    double lastAngleDeg;
    int numParticles;
    double sensorSigma;
    double maxDist;
    double maxSensorOffset;
    bool quadrantFilter;

    static constexpr int FIELD_SIZE = 144;
    static constexpr int CELL_SIZE = 8;
    static constexpr int GRID_W = FIELD_SIZE / CELL_SIZE;
    static constexpr int GRID_H = FIELD_SIZE / CELL_SIZE;

    std::vector<distanceSub> sensors;

    std::default_random_engine rng;
    std::normal_distribution<double> moveNoise = std::normal_distribution<double>(0.0, 0.05 * sqrt(10));
    std::normal_distribution<double> lateralNoise = std::normal_distribution<double>(0.0, 0.3 * sqrt(10));
    std::normal_distribution<double> resampleNoise = std::normal_distribution<double>(0.0, 0.5);

    void mapObjectsToGrid(FieldMap &fm) {
        for (int gx = 0; gx < GRID_W; gx++)
            for (int gy = 0; gy < GRID_H; gy++) {
                fm.grid[gx][gy].circleIds.clear();
                fm.grid[gx][gy].segmentIds.clear();
            }

        for (int i = 0; i < (int)fm.circles.size(); i++) {
            const auto &c = fm.circles[i];
            int minX = std::max(0, int((c.x - c.r + 0.01) / CELL_SIZE));
            int maxX = std::min(GRID_W - 1, int((c.x + c.r - 0.01) / CELL_SIZE));
            int minY = std::max(0, int((c.y - c.r + 0.01) / CELL_SIZE));
            int maxY = std::min(GRID_H - 1, int((c.y + c.r - 0.01) / CELL_SIZE));
            for (int gx = minX; gx <= maxX; gx++)
                for (int gy = minY; gy <= maxY; gy++)
                    fm.grid[gx][gy].circleIds.push_back(i);
        }

        for (int i = 0; i < (int)fm.segments.size(); i++) {
            const auto &s = fm.segments[i];
            int minX = std::max(0, int((std::min(s.x1, s.x2) + 0.01) / CELL_SIZE));
            int maxX = std::min(GRID_W - 1, int((std::max(s.x1, s.x2) - 0.01) / CELL_SIZE));
            int minY = std::max(0, int((std::min(s.y1, s.y2) + 0.01) / CELL_SIZE));
            int maxY = std::min(GRID_H - 1, int((std::max(s.y1, s.y2) - 0.01) / CELL_SIZE));
            for (int gx = minX; gx <= maxX; gx++)
                for (int gy = minY; gy <= maxY; gy++)
                    fm.grid[gx][gy].segmentIds.push_back(i);
        }
    }

    bool sameQuadrant(double x1, double y1, double x2, double y2) const {
        double qx1 = (x1 < 72) ? 0 : 1;
        double qy1 = (y1 < 72) ? 0 : 1;

        double qx2 = (x2 < 72) ? 0 : 1;
        double qy2 = (y2 < 72) ? 0 : 1;

        return (qx1 == qx2 && qy1 == qy2);
    }

    void adjustDeadReckoning();
    void UpdateParticles();
    void StepMCL();
    double expectedMeasurement(const Pose &p, double globalSensorDx, double globalSensorDy, double dx, double dy, const FieldMap &map) const;
    double raycastDistance(double ox, double oy, double dx, double dy, const FieldMap &map) const;
    bool rayCircle(double ox, double oy, double dx, double dy, const Circle &c, double &tOut) const;
    bool raySegment(double ox, double oy, double dx, double dy, const Segment &s, double &tOut) const;
    void resampleParticles();

    static int MCLThread(void *pVoid);

public:
    MCL(Tracker & t, distanceSub & Left, distanceSub & Front, distanceSub & Right, bool quadrantF = false, int nParticles=500, double sigma=1.5, double maxD=60.0)
        : tracker(t), dLeft (Left), dFront (Front), dRight (Right), quadrantFilter(quadrantF), numParticles(nParticles), sensorSigma(sigma), maxDist(maxD)
    {
        rng.seed(0);
        initMap();
        initMapBack();
        mapObjectsToGrid(mapDefault);
        mapObjectsToGrid(mapBack);
        initParticles(0, 0, 90);

        maxSensorOffset = 0;
        for(auto&sensor : sensors) {
            maxSensorOffset = fmax(maxSensorOffset, sensor.dx() * sensor.dx() + sensor.dy() * sensor.dy());
        }
        maxSensorOffset = sqrt(maxSensorOffset);
    }

    void initParticles(double x, double y, double headingDeg) {
        std::normal_distribution<double> noise(0.0, 0.2);
        particles.clear();
        for (int i = 0; i < numParticles; i++) {
            particles.emplace_back(x + noise(rng), y + noise(rng), headingDeg);
        }
        adjustedDeadReckoning.x = x;
        adjustedDeadReckoning.y = y;
        adjustedDeadReckoning.headingDeg = headingDeg;
    }

    void initMap() {
        mapDefault.segments.emplace_back(0.5,0.5,143.5,0.5);
        mapDefault.segments.emplace_back(143.5,0.5,143.5,143.5);
        mapDefault.segments.emplace_back(143.5,143.5,0.5,143.5);
        mapDefault.segments.emplace_back(0.5,143.5,0.5,0.5);

        mapDefault.circles.emplace_back(24,3,2.5);
        mapDefault.circles.emplace_back(24,141,2.5);
        mapDefault.circles.emplace_back(120,3,2.5);
        mapDefault.circles.emplace_back(120,141,2.5);
        
        mapDefault.segments.emplace_back(122.03,93.688,121.189,92.85);
        mapDefault.segments.emplace_back(120.745,92.407,120.375,92.049);
        mapDefault.segments.emplace_back(120.375,92.049,120.016,92.407);
        mapDefault.segments.emplace_back(119.574,92.848,118.732,93.689);
        mapDefault.segments.emplace_back(26.03,93.688,25.189,92.85);
        mapDefault.segments.emplace_back(24.745,92.407,24.375,92.049);
        mapDefault.segments.emplace_back(24.375,92.049,24.016,92.407);
        mapDefault.segments.emplace_back(23.574,92.848,22.732,93.689);
        mapDefault.segments.emplace_back(121.96,49.31,121.119,50.151);
        mapDefault.segments.emplace_back(120.677,50.593,120.301,50.969);
        mapDefault.segments.emplace_back(120.301,50.969,119.947,50.593);
        mapDefault.segments.emplace_back(119.506,50.147,118.67,49.31);
        mapDefault.segments.emplace_back(25.96,49.31,25.119,50.151);
        mapDefault.segments.emplace_back(24.677,50.593,24.301,50.969);
        mapDefault.segments.emplace_back(24.301,50.969,23.947,50.593);
        mapDefault.segments.emplace_back(23.506,50.147,22.67,49.31);
        mapDefault.segments.emplace_back(74.424,71.019,73.535,70.442);
        mapDefault.segments.emplace_back(71.021,74.426,70.448,73.532);
        mapDefault.segments.emplace_back(69.47,72.559,68.575,71.979);
        mapDefault.segments.emplace_back(72.552,69.465,71.975,68.575);
    }

    void initMapBack() {
        mapBack.segments.emplace_back(0.5,0.5,143.5,0.5);
        mapBack.segments.emplace_back(143.5,0.5,143.5,143.5);
        mapBack.segments.emplace_back(143.5,143.5,0.5,143.5);
        mapBack.segments.emplace_back(0.5,143.5,0.5,0.5);

        mapBack.circles.emplace_back(24,3,2.5);
        mapBack.circles.emplace_back(24,141,2.5);
        mapBack.circles.emplace_back(120,3,2.5);
        mapBack.circles.emplace_back(120,141,2.5);

        mapBack.segments.emplace_back(120.167,50.815,119.948,50.593);
        mapBack.segments.emplace_back(120.318,50.955,120.167,50.815);
        mapBack.segments.emplace_back(122.13,49.14,121.524,49.747);
        mapBack.segments.emplace_back(120.68,50.593,120.401,50.873);
        mapBack.segments.emplace_back(120.401,50.873,120.318,50.955);
        mapBack.segments.emplace_back(118.494,49.142,119.1,49.748);
        mapBack.segments.emplace_back(120.479,92.152,120.379,92.053);
        mapBack.segments.emplace_back(120.379,92.053,120.281,92.152);
        mapBack.segments.emplace_back(119.181,93.263,118.585,93.864);
        mapBack.segments.emplace_back(120.281,92.152,120.025,92.41);
        mapBack.segments.emplace_back(120.737,92.408,120.479,92.152);
        mapBack.segments.emplace_back(122.2,93.857,121.592,93.254);
        mapBack.segments.emplace_back(24.479,92.152,24.379,92.053);
        mapBack.segments.emplace_back(24.379,92.053,24.281,92.152);
        mapBack.segments.emplace_back(23.181,93.263,22.585,93.864);
        mapBack.segments.emplace_back(24.281,92.152,24.025,92.41);
        mapBack.segments.emplace_back(24.737,92.408,24.479,92.152);
        mapBack.segments.emplace_back(26.2,93.857,25.592,93.254);
        mapBack.segments.emplace_back(22.494,49.142,23.1,49.748);
        mapBack.segments.emplace_back(24.401,50.873,24.318,50.955);
        mapBack.segments.emplace_back(24.68,50.593,24.401,50.873);
        mapBack.segments.emplace_back(26.13,49.14,25.524,49.747);
        mapBack.segments.emplace_back(24.318,50.955,24.167,50.815);
        mapBack.segments.emplace_back(24.167,50.815,23.948,50.593);
        mapBack.segments.emplace_back(68.574,71.979,69.262,72.349);
        mapBack.segments.emplace_back(69.741,72.83,70.172,73.262);
        mapBack.segments.emplace_back(70.652,73.743,71.021,74.428);
        mapBack.segments.emplace_back(71.977,68.574,72.349,69.264);
        mapBack.segments.emplace_back(73.734,70.664,74.426,71.023);
        mapBack.segments.emplace_back(72.826,69.746,73.256,70.181);
    }

    void Start() {
        if (!running) {
            running = true;
            if(dLeft.installed()) {
                sensors.push_back(dLeft);
                sensorMapIndex.push_back(0);
            }
            if(dFront.installed()) {
                sensors.push_back(dFront);
                sensorMapIndex.push_back(1);
            }
            if(dRight.installed()) {
                sensors.push_back(dRight);
                sensorMapIndex.push_back(0);
            }
            lastAxial = tracker.getAxial();
            lastLateral = tracker.getLateral();
            lastAngleDeg = tracker.getHeading();
            accDx = 0.0;
            accDy = 0.0;
            initParticles(tracker.getX(),tracker.getY(),lastAngleDeg);

            if (!mclTask) mclTask = new vex::task(MCLThread, this);

            std::cout<<"MCL Initialized. Sensor Count: "<<sensors.size()<<std::endl;
        }
    }



    void Stop() { running = false; }
    bool Running() const { return running; }

    Pose estimatePose() const {
        double sumX=0, sumY=0, sumW=0;
        for (auto &p : particles) {
            sumW += p.weight;
            sumX += p.x * p.weight;
            sumY += p.y * p.weight;
        }

        if(sumW <= 0 || particles.size() == 0) return adjustedDeadReckoning;

        return Pose(sumX/sumW, sumY/sumW, adjustedDeadReckoning.headingDeg);
    }

    double getVarX() {
        double varX = 0.0;
        Pose est = estimatePose();
        for (auto &p : particles) {
            double dx = p.x - est.x;
            varX += p.weight * dx * dx;
        }
        return varX;
    }

    double getVarY() {
        double varY = 0.0;
        Pose est = estimatePose();
        for (auto &p : particles) {
            double dy = p.y - est.y;
            varY += p.weight * dy * dy;
        }
        return varY;
    }

    double getX(bool weightedAverage = false) {
        if(weightedAverage) return estimatePose().x;
        return adjustedDeadReckoning.x;
    }

    double getY(bool weightedAverage = false) {
        if(weightedAverage) return estimatePose().y;
        return adjustedDeadReckoning.y;
    }

    void setX(double x) {
        adjustedDeadReckoning.x = x;
        accDx = 0;
        std::cout<<"Set MCL X to "<<x<<std::endl;
        for (auto &p : particles) p.x = x;
    }

    void setY(double y) {
        adjustedDeadReckoning.y = y;
        accDy = 0;
        std::cout<<"Set MCL Y to "<<y<<std::endl;
        for (auto &p : particles) p.y = y;
    }

    void setTrackerToMCL() {
        Pose est = estimatePose();
        double varX = 0.0, varY = 0.0;
        for (auto &p : particles) {
            double dx = p.x - est.x;
            double dy = p.y - est.y;
            varX += p.weight * dx * dx;
            varY += p.weight * dy * dy;
        }

        const double threshold = 150.0; //arbitrary
        std::cout << "variances: " << varX << ", " << varY << std::endl;
        if (varX <= threshold || varY <= threshold) {
            std::cout << "passed MCL confidence threshold" << std::endl;
            double tempX = adjustedDeadReckoning.x;
            double tempY = adjustedDeadReckoning.y;
            if(varX > threshold) {
                tempX = tracker.getX();
                std::cout << "skip X" << std::endl;
            }
            if(varY > threshold) {
                tempY = tracker.getY();
                std::cout << "skip Y" << std::endl;
            }
            tracker.set(tempX, tempY, 361);
            std::cout << "new coords: " << tempX << ", " << tempY << std::endl;
            /*lastAxial = 0;
            lastLateral = 0;*/ // changed tracker instead
        }
    }
};

#endif
