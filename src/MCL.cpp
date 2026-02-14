#include "MCL.h"
#include "global.h"
#include <algorithm>
#include <cmath>
#include <vex.h>
#include <sstream>

using namespace vex;

void MCL::adjustDeadReckoning() {

    Pose est = estimatePose();

    double varX = getVarX();
    double varY = getVarY();

    const double good = 1.25;
    const double bad  = 2.5;
    double trustX, trustY;

    if (varX <= good) trustX = 1.0;
    else if (varX >= bad) trustX = 0.0;
    else trustX = (bad - varX) / (bad - good);

    if (varY <= good) trustY = 1.0;
    else if (varY >= bad) trustY = 0.0;
    else trustY = (bad - varY) / (bad - good);

    const double baseAlpha = 0.3;
    double alphaX = baseAlpha * trustX;
    double alphaY = baseAlpha * trustY;

    adjustedDeadReckoning.x += alphaX * (est.x - adjustedDeadReckoning.x);
    adjustedDeadReckoning.y += alphaY * (est.y - adjustedDeadReckoning.y);
}

// updates particle positions
void MCL::UpdateParticles() {

    double axial = tracker.getAxial();
    double lateral = tracker.getLateral();

    double deltaAxial = axial - lastAxial;
    double deltaLateral = lateral - lastLateral;

    // calculate heading info
    double angle = tracker.getRotation();
    double radians = (angle + lastAngleDeg) * PI / 360.0; // average heading
    double deltaRadians = (angle - lastAngleDeg) * PI / 180.0;

    // calculate local x and y coordinates
    double localX = 0;
    double localY = 0;

    if (deltaRadians == 0) {
        localX = deltaLateral;
        localY = deltaAxial;
    } else {
        localX = 2 * sin(deltaRadians / 2) * (deltaLateral / deltaRadians);
        localY = 2 * sin(deltaRadians / 2) * (deltaAxial / deltaRadians);
    }

    // update global position
    double dx = localY * cos(radians) + localX * -sin(radians);
    double dy = localY * sin(radians) + localX * cos(radians);

    accDx += dx;
    accDy += dy;

    adjustedDeadReckoning.x += dx;
    adjustedDeadReckoning.y += dy;
    adjustedDeadReckoning.headingDeg = angle;

    lastAxial = axial;
    lastLateral = lateral;
    lastAngleDeg = angle;
}

void MCL::StepMCL() {

    for(auto &p : particles) {
        p.logW = 0.0;
    }

    double latDx = -accDy;
    double latDy = accDx;

    std::uniform_real_distribution<double> dist(4, 140);
    for (auto &p : particles) {
        double scale = 1.0 + moveNoise(rng);
        double latNoise = lateralNoise(rng);

        p.x += scale * accDx + latDx * latNoise;
        p.y += scale * accDy + latDy * latNoise;

        // randomly place in field if out of bounds
        if(p.x <= 0 || p.x >= 144 || p.y <= 0 || p.y >= 144) {
            p.x = dist(rng);
            p.y = dist(rng);
        }
    }

    accDx = 0;
    accDy = 0;

    double mult = 1 / (2.0 * sensorSigma * sensorSigma);
    double heading = adjustedDeadReckoning.headingDeg;

    std::vector<int> validCount(particles.size(), sensors.size());

    double headingCos = cos(deg2rad(heading));
    double headingSin = sin(deg2rad(heading));

    // compute occupied grid cells from particle positions
    std::set<std::pair<int,int>> occupiedCells;
    for(auto &p : particles) {
        occupiedCells.emplace(int(p.x / CELL_SIZE),int(p.y / CELL_SIZE));
    }

    // collect grid candidates for each map
    auto collectCandidates = [&](FieldMap &fm) {
        fm.tempCircleIds.clear();
        fm.tempSegmentIds.clear();
        int neighborLim = int(ceil((maxDist + CELL_SIZE + maxSensorOffset) / CELL_SIZE));
        double maxDistCellSquared = (maxDist + maxSensorOffset) * (maxDist + maxSensorOffset) / (CELL_SIZE * CELL_SIZE);
        for (auto &[gx,gy] : occupiedCells) {
            for(int i = std::max(gx - neighborLim, 0); i <= std::min(gx + neighborLim, GRID_W - 1); i++) {
                for(int j = std::max(gy - neighborLim, 0); j <= std::min(gy + neighborLim, GRID_H - 1); j++) {
                    int dx = std::max(abs(gx - i) - 1, 0);
                    int dy = std::max(abs(gy - j) - 1, 0);
                    if(dx * dx + dy * dy > maxDistCellSquared) continue;
                    if (!sameQuadrant((gx+0.5)*CELL_SIZE,(gy+0.5)*CELL_SIZE,(i+0.5)*CELL_SIZE,(j+0.5)*CELL_SIZE)) continue;
                    if(autonMode == 3 || autonMode == 6) {
                        if(gx >= 9 && gy <= 2) continue;
                    }
                    for (int c : fm.grid[i][j].circleIds) fm.tempCircleIds.insert(c);
                    for (int s : fm.grid[i][j].segmentIds) fm.tempSegmentIds.insert(s);
                }
            }
        }
    };
    collectCandidates(mapDefault);
    collectCandidates(mapBack);

    for (size_t s = 0; s < sensors.size(); s++) {
        auto &sensor = sensors[s];
        FieldMap &map = (sensorMapIndex[s] == 0) ? mapDefault : mapBack;

        // sensor raycast's dx and dy
        double dx = cos(deg2rad(heading + sensor.angleDeg()));
        double dy = sin(deg2rad(heading + sensor.angleDeg()));

        // sensor's global position relative to particle
        double sensorDx = sensor.dx() * headingCos - sensor.dy() * headingSin;
        double sensorDy = sensor.dx() * headingSin + sensor.dy() * headingCos;

        double measured = sensor.getDistance();
        for (size_t i = 0; i < particles.size(); i++) {
            auto &p = particles[i];
            double expected = expectedMeasurement(p, sensorDx, sensorDy, dx, dy, map);
            double pMeasured = measured;
            if(quadrantFilter){
                if (!sameQuadrant(p.x, p.y, p.x + sensorDx + dx * measured, p.y + sensorDy + dy * measured)) {
                    validCount[i]--;
                    continue;
                }
            }
            if (expected > maxDist) expected = maxDist;

            double err = expected - pMeasured;

            p.logW -= err * err * mult;
        }
    }
    double logSize = log(particles.size());
    for (size_t i = 0; i < particles.size(); i++) {
        auto &p = particles[i];
        int nValid = validCount[i];

        if (nValid == 0) {
            p.logW = -logSize;
        } else {
            // normalize for number of contributing sensors
            p.logW /= nValid;
        }
    }

    double maxLogW = -1e300;
    for (auto &p : particles) {
        maxLogW = fmax(maxLogW, p.logW);
    }

    double sumW = 0.0;
    for (auto &p : particles) {
        p.weight = exp(p.logW - maxLogW);
        sumW += p.weight;
    }

    if (sumW <= 0) {
        for (auto &p : particles) {
            p.weight = 1.0 / numParticles;
        }
    } else {
        for (auto &p : particles) {
            p.weight /= sumW;
        }
    }

    adjustDeadReckoning();
    resampleParticles();
}

double MCL::expectedMeasurement(const Pose &p, double globalSensorDx, double globalSensorDy, double dx, double dy, const FieldMap &map) const {
    double ox = p.x + globalSensorDx;
    double oy = p.y + globalSensorDy;
    double measuredDist = raycastDistance(ox, oy, dx, dy, map);

    /*if (quadrantFilter) {
        // compute endpoint of the ray
        double ex = ox + measuredDist * dx;
        double ey = oy + measuredDist * dy;

        if(!sameQuadrant(p.x, p.y, ex, ey)) {
            return maxDist;
        }
    }*/

    return measuredDist;
}

double MCL::raycastDistance(double ox, double oy, double dx, double dy, const FieldMap &map) const {

    double best = maxDist;

    for (int c : map.tempCircleIds) {
        double t;
        if (rayCircle(ox, oy, dx, dy, map.circles[c], t)) best = std::min(best, t);
    }

    for (int s : map.tempSegmentIds) {
        double t;
        if (raySegment(ox, oy, dx, dy, map.segments[s], t)) best = std::min(best, t);
    }

    return best;
}

bool MCL::rayCircle(double ox, double oy, double dx, double dy, const Circle &c, double &tOut) const {
    double cx = c.x - ox;
    double cy = c.y - oy;

    double proj = cx * dx + cy * dy;

    // if circle is behind ray, no hit
    if (proj < 0) return false;

    double closest2 = (cx*cx + cy*cy) - proj*proj;
    double r2 = c.r * c.r;

    // miss
    if (closest2 > r2) return false;

    double thc = sqrt(r2 - closest2);

    tOut = proj - thc;

    if (tOut < 0) tOut = proj + thc;

    return tOut >= 0;
}

bool MCL::raySegment(double ox,double oy,double dx,double dy,const Segment &s,double &tOut) const {
    double rx = s.x2 - s.x1, ry = s.y2 - s.y1;
    double det = -dx*ry + dy*rx;
    if (fabs(det) < 1e-9) return false;
    double cx = s.x1 - ox, cy = s.y1 - oy;
    double t = (cx*(-ry) - cy*(-rx))/det;
    if (t < 0) return false;
    double u = (dx*cy - dy*cx)/det;
    if (u >= 0 && u <= 1) { tOut = t; return true; }
    return false;
}

void MCL::resampleParticles() {
    std::vector<Pose> newParticles;
    newParticles.reserve(particles.size());

    // compute cumulative weights
    std::vector<double> cdf(particles.size());
    cdf[0] = particles[0].weight;
    for (size_t i = 1; i < particles.size(); i++) cdf[i] = cdf[i-1] + particles[i].weight;

    std::uniform_real_distribution<double> dist(0.0, 1.0 / particles.size());
    double r = dist(rng);
    size_t i = 0;

    // spread computation
    Pose est = estimatePose();
    double spread = 0.0;
    for (auto &p : particles) {
        double dx = p.x - est.x;
        double dy = p.y - est.y;
        spread += dx*dx + dy*dy;
    }
    spread = sqrt(spread / particles.size());
    double mult = std::min(1.0, std::max(spread, 0.25));

    for (size_t m = 0; m < particles.size(); m++) {
        double u = r + m * 1.0 / particles.size();
        while (u > cdf[i] && i < particles.size()-1) i++;
        Pose base = particles[i];
        newParticles.emplace_back(base.x + resampleNoise(rng) * mult, base.y + resampleNoise(rng) * mult);
    }

    particles = newParticles;
}


int MCL::MCLThread(void *pVoid) {
    MCL *pThis = (MCL*) pVoid;

    do {
        /*std::cout.flush();
        std::stringstream ss;
        ss << (Brain.Timer.time(msec));*/

        for(int i=0;i<10;i++) {
            task::sleep(10 * (i!=0));
            pThis->UpdateParticles();

            //ss << "," << pThis->tracker.getAxial();
            //ss << "," << pThis->tracker.getHeading();
        }

        //ss << "," << pThis->dLeft.getDistance();
        //ss << "," << pThis->dFront.getDistance();
        //ss << "," << pThis->dRight.getDistance();

        pThis->StepMCL();

        /*std::cout << ss.str() << std::endl;
        std::cout.flush();*/
        task::sleep(5);
    } while (pThis->Running());

    return 0;
}
