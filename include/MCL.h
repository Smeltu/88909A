#ifndef __MCL__
#define __MCL__

#include "Tracker.h"
#include <iostream>
#include <vector>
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

struct FieldMap {
    std::vector<Circle> circles;
    std::vector<Segment> segments;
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
    bool quadrantFilter;
    
    std::vector<distanceSub> sensors;

    std::default_random_engine rng;
    std::normal_distribution<double> moveNoise = std::normal_distribution<double>(0.0, 0.05 * sqrt(10));
    std::normal_distribution<double> lateralNoise = std::normal_distribution<double>(0.0, 0.3 * sqrt(10));
    std::normal_distribution<double> resampleNoise = std::normal_distribution<double>(0.0, 0.5);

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
        initParticles(0, 0, 90);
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
        mapDefault.segments.emplace_back(26.828,48,24,50.828);
        mapDefault.segments.emplace_back(24,50.828,21.172,48);

        mapDefault.circles.emplace_back(24,141,2.5);
        mapDefault.segments.emplace_back(26.828,96,24,93.172);
        mapDefault.segments.emplace_back(24,93.172,21.172,96);

        mapDefault.circles.emplace_back(120,3,2.5);
        mapDefault.segments.emplace_back(117.172,48,120,50.828);
        mapDefault.segments.emplace_back(120,50.828,122.828,48);

        mapDefault.circles.emplace_back(120,141,2.5);
        mapDefault.segments.emplace_back(117.172,96,120,93.172);
        mapDefault.segments.emplace_back(120,93.172,122.828,96);

        mapDefault.segments.emplace_back(71.646,69.172,69.172,71.646);
        mapDefault.segments.emplace_back(74.828,72.354,72.354,74.828);
    }

    void initMapBack() {
        mapBack.segments.emplace_back(0.5,0.5,143.5,0.5);
        mapBack.segments.emplace_back(143.5,0.5,143.5,143.5);
        mapBack.segments.emplace_back(143.5,143.5,0.5,143.5);
        mapBack.segments.emplace_back(0.5,143.5,0.5,0.5);

        mapBack.circles.emplace_back(24,3,2.5);
        mapBack.segments.emplace_back(27.203,48,24,50.828);
        mapBack.segments.emplace_back(24,50.828,21.547,48);

        mapBack.circles.emplace_back(24,141,2.5);
        mapBack.segments.emplace_back(27.203,96,24,93.172);
        mapBack.segments.emplace_back(24,93.172,21.547,96);

        mapBack.circles.emplace_back(120,3,2.5);
        mapBack.segments.emplace_back(117.547,48,120,50.828);
        mapBack.segments.emplace_back(120,50.828,123.203,48);

        mapBack.circles.emplace_back(120,141,2.5);
        mapBack.segments.emplace_back(117.547,96,120,93.172);
        mapBack.segments.emplace_back(120,93.172,123.203,96);

        mapBack.segments.emplace_back(71.646,69.172,69.172,71.646);
        mapBack.segments.emplace_back(74.828,72.354,72.354,74.828);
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
            std::cout<<"MCL Sensor Count: "<<sensors.size()<<std::endl;
            lastAxial = tracker.getAxial();
            lastLateral = tracker.getLateral();
            lastAngleDeg = tracker.getHeading();
            accDx = 0.0;
            accDy = 0.0;
            initParticles(tracker.getX(),tracker.getY(),lastAngleDeg);

            if (!mclTask) mclTask = new vex::task(MCLThread, this);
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
        for (auto &p : particles) p.x = x;
    }

    void setY(double y) {
        adjustedDeadReckoning.y = y;
        accDy = 0;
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

    bool sameQuadrant(double x1, double y1, double x2, double y2) const {
        double qx1 = (x1 < 72) ? 0 : 1;
        double qy1 = (y1 < 72) ? 0 : 1;

        double qx2 = (x2 < 72) ? 0 : 1;
        double qy2 = (y2 < 72) ? 0 : 1;

        return (qx1 == qx2 && qy1 == qy2);
    }

    const std::vector<Pose> &getParticles() const { return particles; }
};

#endif