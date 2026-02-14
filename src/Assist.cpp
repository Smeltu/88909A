#include "Assist.h"
#include "iostream"

using namespace vex;

Assist::Assist(bool mirrored):
m_Mirrored(mirrored),
forw(false),
back(false),
counter(12),
colorSort(0),
stall(true),
averageColor(38),
intakeMode(0) {}

void Assist::scheduleCheck() {
  if(colorSort < -2) {
    colorSort++;
    return;
  }
  if(colorSort == -2) {
    intakeStop();
    colorSort = -1 * (autonMode == 7); //note: colorsort is off
    return;
  }
}

void Assist::Run() {
  RunIntake();
}

int a = 0;
void Assist::RunIntake() {
  // Intake control logic

  if(!forw && !back) {
    counter = 20;
    return;
  }

  if(counter == -10 || ((IntakeA.velocity(pct) != 0 || IntakeB.velocity(pct) != 0) && counter > 0 && counter <= 20)) {
    counter = 20;
  } else if(counter > 20) {
    counter -= 0.1;
  } else if(stall) {
    counter -= 0.5;
  }

  // Control intake motor based on conditions
  if((forw && counter > 0)) {
    if(counter > 20) {
      Intake.spin(forward, 5, vex::voltageUnits::volt);
    } else {
      Intake.spin(forward, 12, vex::voltageUnits::volt);
    }
  } else {
    Intake.spin(reverse, 12, vex::voltageUnits::volt);
  }
}
